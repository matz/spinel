/* analyze_elab.c -- the load-phase elaborator's record (#9898).

   CRuby builds a program's classes by running its load phase: the files in
   load order, each file's statements in order, and class bodies as they
   run. The record says where in that phase each statement runs, so that a
   question of order ("was this defined before that call?") is read from it
   rather than from node ids, which are a file's own order only.

   A point is (region, seq). Region 0 is the load phase the load graph
   places (#10305): the entry, and each file at the statement that first
   loads it (prog_ordered_load). Each file it does not place (one loaded
   under a condition, in a method or a block, or by a computed path) has a
   region of its own after them, whose points order among themselves and
   against any other region are UNKNOWN. seq counts the statements in the
   order they run. The walk:
     - enters a file at its load: its root's point, its BEGIN blocks, then
       its statements;
     - enters the bodies that run where they stand: class, module and
       `class << x` bodies, BEGIN blocks, and the blocks the load phase runs
       at once (class_eval and the other eval and exec forms, the class
       builders, and the builtin iterators: each, times, loop, tap, ...);
     - enters the branches of a condition, a loop or a rescue, whose
       statements may not run: their points are `may`; so are those of a
       block given to any other call (a program method's), which may run
       before the call answers;
     - does not enter method bodies, lambdas and the blocks kept to run
       later (proc, define_method, Thread.new, at_exit, ...): elab_point_of
       answers no point there.
   Any other node takes the point of its nearest walked statement. The walk
   follows the load phase's control flow over statements, which is not a
   value-position question, so it is its own recursion over the few node
   kinds that hold statements (value_pos.h walks the nodes a value comes
   from, and never enters a block).

   The map is a function of the tree as it stands, rebuilt when the node
   table changes, as the parent map is: the readers ask the order ahead of
   the scope walk (the builtins/ per-call-site copies) and after it, of
   nodes later passes add.

   prog_order and prog_sort read the map (analyze_program.c), by the rank of
   the top-level statement holding each node and node ids within one, which
   is the order they gave before the map. SPINEL_ELAB_CHECK=1 compares each
   of their answers with the full points' (elab_order) and reports where the
   two differ. */

#include "analyze_internal.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "holder.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include "timing.h"
#include <limits.h>

int g_dump_load_record = 0;

/* One walked statement. top is the index of the top-level statement (or
   file root) holding it, and rank, on that one, its place in the order
   prog_order reads: each file's statements in their list order, a placed
   file's right after its load (a BEGIN block keeps its place in the list
   there; the walk runs it first). -1 outside region 0. last is the last
   statement of the bodies it runs, which run before it completes. partial:
   it runs at once if at all, but maybe not at all or cut short (in an
   iterator's block, which may run no time, or a begin body with rescue
   clauses, where a raise skips the rest): a write there is on no path for
   sure. rep: the nearest statement around it whose body may run more than
   once (a loop, an iterator's block, a begin body a rescue may retry), -1
   for none: a statement after it in that body may also run before it.
   fmay, fpartial: may and partial counted from the frame (ElabPos): a
   class body opened in an iterator's block runs its statements whole.
   list: the statement list it is an element of (a StatementsNode; -1 for
   a lone expression), up: the statement whose body holds it (-1 at a
   file's top level), which lr_may_dominates climbs. kept: in a block a
   call may keep to run later (ElabPos.kept). runs: it may run code of the
   program's (lr_run_points); nrun: how many statements before it
   do. bmay: in a top-level reopening of a builtin class under a condition
   (ElabPos.bmay), whose defs run only where the condition held, though
   the class is there either way (lr_def_applied). blk, skip, unsure:
   whether it is in an iterator's block, and surely not reached or not
   known to be reached when its frame's body runs, by the iterators' blocks
   around it (ElabPos.blk, skip, unsure): how far a module_function there
   reaches (lr_word_reach). */
typedef struct { int node, file, region, top, rank, depth, frame, last, rep; unsigned char may, partial, fmay, fpartial, kept; int list, up, nrun; unsigned char runs, bmay, blk, skip, unsure; } LrStmt;

/* The extent of a body (the record's, from the record alone: syntax and lr_rta's
   own call binding, never types): the code that runs when something else does,
   a method body, a lambda or proc, a block, an END or at_exit body, a region
   loaded at no load point. A node takes the extent of the innermost body around
   it; its statement's point is what stands in for it where it has one.
   from: the first statement of region 0 it may start on (0: anywhere, LR_NEVER:
   never, LR_POST: only after the load phase: an exit handler's, an --ext-entry
   method's); sure: the first statement after which it has certainly run at
   least once (LR_NEVER: none is certain); count: most runs from `from`
   (LR_CNT_*); kept: it runs at a time the syntax does not tell (a block whose
   call keeps it or the record does not know, a lambda or proc, a handler).
   A block's runs and inplace are its call's reading (elab_block_runs, and
   whether it runs where the call does: elab_blocks_run_at_once), as of the last
   ask: passes add methods that change what a call may reach, and the parents
   asked through differ (the tree's, the record's), so each ask reads it again.
   hist, bind: what lr_rta saw of a def: the
   history of its name, the call that reached it alone. dm: a define_method
   block of a version the record holds, whose from lr_rta gives as a def's (the
   first statement a call of the method it makes is reached on). */
enum { LR_NEVER = INT_MAX, LR_POST = INT_MAX - 1 };
enum { LR_B_DEF, LR_B_LAMBDA, LR_B_BLOCK, LR_B_END, LR_B_REGION };
enum { LR_CNT_ZERO, LR_CNT_ONCE, LR_CNT_MANY };
typedef struct LrExt {
  int node, from, sure, hist, bind;
  unsigned char body, count, kept, cb, timed, redo, dm;
  signed char runs, inplace;
} LrExt;

/* The order questions SPINEL_ELAB_CHECK counts, by reader */
typedef struct { const char *reader; long asked, differ; } LrCheck;
enum { LR_CHECK_MAX = 32, LR_CHECK_SHOW = 100 };

enum { LR_LATE = 1, LR_BODY = 2 };   /* runs later: in a method body, a lambda or a block kept to run later; in a method body */
/* A placed statement's frame facts of a body in a value (LrNbody.f, lr_form_stmt): the body runs whole once it opens
   (the blocks around its statement surely run it); the statement may not run where its statement does, or may run
   partly (after a statement of the body, or behind a part of its statement, that may raise in a rescued begin) */
enum { LR_NF_OPENS = 1, LR_NF_MAY = 2, LR_NF_PARTIAL = 4 };

/* A method the walk has recorded a version of that CRuby tells its class
   (sg: its singleton's) the hook of: recorded as the statement it stands in
   is (lr_method), consumed as the scope walk leaves that statement
   (elab_fire_after). kind is the version's LrKind, vis its visibility, node
   the form that made it (a def, a call), name the method's. A mixin's
   event (mix: 1 + its LrMixKind) is the module's: cls the includer, mod the
   module, arg the mixin's argument naming it, name the hook's. */
typedef struct { int stmt, cls, node, mod, arg; unsigned char sg, kind, vis, mix; char *name; } LrEvent;

/* A def of the program's, by its name (LoadRecord.defs) */
typedef struct { const char *name; int node; } LrSite;
typedef struct { const char *name; int node, owner; } LrCvarWrite;   /* a class variable written in owner's body */

/* Flat constant slots: first plain write, earliest other write, and the
   earliest sure/possible completions in each load region. */
typedef struct LrSlot { const char *name; int first, next, points, other; LoadPoint done, from; } LrSlot;
typedef struct LrSlotPoint { int region, sure, any, next; } LrSlotPoint;

/* How deep lr_body_defines follows the calls of the methods it reads, one
   name to the next, before it answers that they may define. A def is on
   the stack once for each memo key (a cycle answers its guess), so this
   only bounds the stack: a program with packages (date, digest, time)
   runs past 64 names from one class-body call, all of which the record
   can read */
#define LR_DEFINES_DEPTH 256
/* ...and how deep lr_node_defines goes into the nodes of all the bodies it
   is reading at once, before it answers that they may define: the C stack
   a deep chain of deeply nested bodies takes is bounded by this one */
#define LR_NODES_DEPTH 8192

struct LoadRecord {
  LrStmt *st; int nst, cst;  /* the walked statements, in the order they run: seq is the index */
  int *at;                   /* [n] each node's statement; -1 under no file's root */
  unsigned char *bits;       /* [n] LR_* */
  int n, ncap, nregion;
  signed char *once; int nonce; unsigned long once_of;   /* [nonce] by node, in the call plan's frame: elab_blocks_run_at_once's answer + 1, 0 for not asked yet; of the histories at hgen once_of */
  struct ElabWalk *walk;     /* the registration's walk, while it runs (elab_walk_enter) */
  ANameHash cfirst; struct LrCallSt *cfirst_cs; int cfirst_done;   /* the statements of region 0 that call each name outside a method body, and whether a call is elsewhere (elab_accessor_first), of the nodes below cfirst_done (lr_calls_scan) */
  ANameHash cn_name, cn_leaf; int *cn_cls, cn_n, cn_cap, cn_done;   /* the classes registered so far, each by its Ruby name and by the last segment of it, in class order (lr_walk_class_by_name) */
  unsigned ver, base_ver;    /* the node table the map is of; version minus str_swap_ver */
  unsigned char built_str_clean; /* 1 when built with nt->nstr_swaps == 0 */
  int check, shown;
  LrCheck fam[LR_CHECK_MAX];
  double ms; int builds;
  /* the call plan's frame (elab_plan_enter): the map one build made, swapped
     in while call_target asks its questions, with the parents it climbed and
     the run points made of it (lr_run_points) */
  struct LrPlan { LrStmt *st; int nst, cst, *at; unsigned char *bits; int n, ncap, nregion, runs_of, runs_ncls, nrun, *rend, *rinst, *rentry, *rmade; unsigned long runs_hgen; struct LrExt *ext; int *extix, next, cext, cextix; } plan;
  int *up, nup;              /* [nup] the parent each node's point was climbed from (lr_par) */
  unsigned char *kd;         /* [nup] each node's part kind and defer bit as the climb left them (lr_points_extend) */
  int extends;               /* the builds lr_points_extend made of appended nodes alone */
  int kd_roots, *kd_root_ids;   /* the table's roots when kd was left */
  int *plan_par, plan_depth;
  unsigned char plan_made;
  /* lr_call_point's last answer, under the state it was asked in */
  struct LrCallPt { int made, id, cls, plan, ok; unsigned long edits; unsigned shape; unsigned long hgen; ElabStamp st; LoadPoint p; } callpt;
  unsigned char hold;        /* elab_hold: 1 asked for, 2 the map is made and kept as it is */
  /* the histories (elab_program) */
  int recorded;
  int frontier;              /* the statements recorded so far, in seq order: while the walk records, a query at p is complete for p.seq <= frontier (lr_ready) */
  struct ElabRec *rec;       /* the record's state while elab_program makes it */
  /* the bodies in a value the record places at their statements (lr_nested_body), by class or module node (nb_of:
     [nnb_of] the node's index in nb + 1, 0 for none): the body statements recorded placed (placed) and the visibility
     they leave (vs), which the rest, lr_body_defs, follow, whether the body is held (lr_nested_hold: recorded as an
     unplaced body is, kept when the record is made again), and the histories of the versions it recorded placed (h:
     the last in nbh, a list through next, -1 for none, each with its body), the names lr_nested_hold asks; f, nf:
     the frame facts of its placed statements (nbf[f..f+nf), LR_NF_*, lr_form_stmt) */
  struct LrNbody { int node, placed, h, f, nf; unsigned char vs, held; } *nb; int nnb, cnb, *nb_of, nnb_of;
  struct LrNbodyH { int hist, body, next; } *nbh; int nnbh, cnbh;
  unsigned char *nbf; int nnbf, cnbf;
  struct HostStep *host;     /* ...and the host a walk-time form splices through (elab_walk_host) */
  LrEvent *ev; int nev, cev;   /* the hook events of the statements recorded and not yet left by the scope walk */
  struct LrHist *hist; int nhist, chist, *hhead, nhbuckets;   /* nhbuckets: hhead's heads, grown with the histories (lr_hist) */
  /* [ncls] main's history (Object's) and each class the walk made, a
     record class's among them (elab_rec_open). One registration makes
     after the walk (an object's singleton class, which its extends and
     defs fill) has methods the record never saw, and no entry (lr_class). */
  struct LrClass *cls; int ncls;
  char **names; int nnames, cnames;     /* the names the program defines methods by, sorted (lr_names_take) */
  LrSite *defs; int ndefs;              /* ...and its defs, sorted by name */
  LrSite *accs; int naccs;              /* ...and its attr forms' readers and writers (a writer's name with its =), sorted by name, at the form */
  LrSite *als; int nals;                /* ...and its aliases of an old name the source spells, by the name they make, at the alias (lr_alias_old) */
  unsigned char callbacks;              /* lr_callbacks_define's memo: 1 + what they may do (LR_OPAQUE_*) */
  unsigned char evhooks;                /* lr_event_hooks' memo: 1 no, 2 yes */
  unsigned char marshal_builtin;        /* lr_marshal_load's memo: 1 `Marshal` is the builtin module's, 2 it may not be */
  char **reopens; int nreopens, creopens;   /* the builtin classes and modules a header of the program reopens, sorted (lr_reopens_take) */
  char **refl; int nrefl, crefl;        /* the names a reflection reader of the source names, sorted (lr_refl_take) */
  char **refl_table[2]; int nrefl_table[2], crefl_table[2];   /* ...those a reader that answers from the table names, by the side it reports (lr_refl_sides) */
  char **refl_cell; int nrefl_cell, crefl_cell;      /* ...a respond_to? the version cells may answer */
  char **refl_capt; int nrefl_capt, crefl_capt;      /* ...a Method's maker that takes the entry, as a call */
  char **refl_maker; int nrefl_maker, crefl_maker;   /* ...a Method's maker that does not (LR_REFL_MAKER, elab_method_captured) */
  char **refl_fixed[2]; int nrefl_fixed[2], crefl_fixed[2];   /* ...the table's readers but a respond_to? or method_defined? of an instance's (elab_method_reflected's class side under an extend) */
  unsigned char refl_any;               /* ...and one names a name the record cannot read */
  unsigned char refl_cell_list;         /* ...a method list the version cells may answer, of any name (list_cells_shape's sides: 1 a class's class-side list, 2 its own instance methods'; 4 a chain's list, list_chain_shape: it answers a body's versions by their cells and the rest by the tables) */
  unsigned char *auto_forms; int nauto_forms;   /* method-table changes and their coverage in the provisional record */
  int *auto_owner; int nauto_owner;               /* placed receiver class + 2, or an LR_AUTO_* state */
  unsigned char auto_pending, auto_unknown;
  unsigned char names_any;              /* ...and one it defines by a name the record cannot read */
  /* ...the blocks of the define_methods whose name the record cannot read,
     each of which defines one method that runs that block: a call of any
     name may run one, and does what its body does (lr_anon_defines) */
  int *anon_blocks; int nanon, canon;
  unsigned char anon_at[3];             /* lr_anon_defines' answer + 1 by its `direct` (0, 1, LR_DEFINES_TREE), 0 not asked yet */
  /* ...while it is asked (anon_busy), the memo answers stored (lr_version
     on an lr_key_memo key), which it takes back where they may rest on
     its guess */
  int nodes_depth;   /* lr_node_defines frames on the C stack (LR_NODES_DEPTH) */
  unsigned char anon_busy, anon_guess;   /* (anon_guess: what the cycle is asked as) */
  /* ...and the defs lr_body_defines is asking (dask, ndask), each with its
     key, the guess an ask of it while it is asked answers (g), the lowest
     def on the stack its answer rests on such a guess of (low), and the
     most the defs of its cycle above it answered (mx); while any is asked
     the memo answers stored are journaled too */
  struct LrDask { int def, low; const char *key; unsigned char g, mx; } dask[LR_DEFINES_DEPTH + 2]; int ndask;
  struct { int a, b; const char *name; } *anon_jr; int nanon_jr, canon_jr;
  const char *watch; char *watch_key[2];   /* ...the name a def-watching ask looks for (lr_between_redefines: lr_node_defines counts a def of it as one that defines) and its two memo keys (lr_body_defines: plain, direct), so the answers it keeps are its own */
  /* the method histories by name (lr_vers_index), as of nentries entries */
  long nentries, indexed;
  unsigned char *clsmod; int clsmod_all; struct { int nhist, ncls, recorded; unsigned ver; } clsmod_of;   /* lr_class_object_modules, and the record state it is of */
  int *mixed, nmixed; struct { int nhist, ncls, recorded; unsigned ver; } mixed_of;   /* lr_mixed */
  /* lr_chain_reach's answers by class side, [2 * (cls + 1) + sg]: 0 not asked yet, 1 every class, else 2 + where in
     list the count (its k) and then the classes start, each with lr_in_ancestry_fixed's answer for it and whether
     lr_mixed has it; seen, walked, depth and up the walk's scratch (a class's mark when reached, a module's when its
     chain is walked, and the deepest start it was walked from, a superclass's mark); ready from lr_mixin_dups_settle
     to lr_record_drop; and the record state the answers are of */
  struct LrAnc { int *at, nlist, clist, *seen, *walked, *depth, *up, mark; struct LrAncK { int k, on, mixed; } *list; unsigned char ready;
                 struct { unsigned long hgen; unsigned shape, ver; int nhist, ncls, nclasses, recorded; } of; } anc;
  int *mby, *mby_at, mby_unknown; struct { int nhist, ncls, recorded; unsigned ver; } mby_of;   /* lr_mixed_by: who mixes each module in, as (class + 1) * 2 + singleton, CSR by module + 1 */
  int *rclass; struct { unsigned long hgen, nedits; unsigned shape, nver; int nclasses; } rclass_of;
  int *cref; int ncref; struct { unsigned long hgen, nedits; unsigned shape, nver; int nclasses, count; } cref_of;   /* [ncref] by node: elab_class_ref_at's answer - LR_BUILTIN + 1 and its core + 2, 0 for not asked yet, and the state it is of */   /* [nclasses] by class: elab_record_class_of's answer + 2, 0 for not asked yet, and the state it is of */
  struct LrSgMaker { int node, cls; unsigned char sure; } *sgm; int nsgm, csgm;   /* lr_sg_makers, with the modules a singleton chain may hold (any of them: sgchain_any) */
  unsigned char *sgchain; int sgchain_any; struct { int recorded, nclasses; unsigned ver; } sgm_of;
  /* elab_class_unsettled's answers from the record, the tables and the
     nodes, by call, class and window start (key: the quadruples, -1 for
     none), asked again each pass, while the epochs in of hold
     (lr_unset_kept) */
  struct LrUnset { int *key; unsigned char *un; int n, cap; struct { unsigned long hgen, nedits; unsigned sgen, shape, tgen, nver; int ncls, nscopes, nclasses; } of; } unset;
  signed char *brings; unsigned long brings_gen; int brings_n;   /* lr_brings_kernel's answer by module: 1 brings Kernel, 2 does not */
  unsigned *mixwalk, mixmark; int mixwalk_n;   /* lr_may_mix's and lr_cut_mix_has's walk: a module's mark once its mixins are searched (lr_mix_walked) */
  unsigned long hgen;        /* bumped by every change to the histories and the mixins, and by each scope owner the record sets */
  const LrDef **cand; int ncand, ccand, cand_bad; unsigned char collect;   /* elab_class_candidates: the writes lr_last_before passes */
  long opened;               /* LrHist.open is of this many entries (lr_open_make), -1 for none made */
  long lated;                /* LrVers.late is of this many entries (lr_late_make), -1 for none made */
  struct LrSettle *set; int nset, cset;   /* the answers recorded ahead of a later region, to recompute (lr_settle_regions) */
  unsigned char unseen;      /* elab_runs_unseen's memo: 1 no, 2 yes */
  unsigned char consts;      /* lr_const_seen's memo: 1 the program makes constants only as it writes them, 2 not */
  struct { int node; char *name; } *srcw; int nsrcw;   /* the constant writes the source has, before any pass (elab_note_const_writes) */
  int *cs_calls; int ncs_calls, ccs_calls; unsigned cs_ver; unsigned long cs_edits; unsigned char cs_built; /* unlowered literal const_set CallNodes */
  /* the value constants' entities elab_const_keys keyed: each one's key,
     and by node, the entity + 1 a write is of or a read names (0: none, a
     class's, or a node made since) */
  char **ckey; int nckey; int *cent; int ncent; int ckey_gen;
  int *cwown;   /* by constant write (and its target): its class, as lr_const_owner numbers it */
  LrSlot *slot; int nslot, cslot, *slot_head, slot_builds;
  LrSlotPoint *slotp; int nslotp, cslotp; long slot_entries;
  /* lr_const_seen's and lr_const_final's facts of every written name (lr_final_index), and what they are of */
  struct LrFinal { const char *name; int writes, headers, next; unsigned char unseen, removed; } *fin; int nfin, cfin, *fin_head;
  struct { int builds, nst; long entries; const int *at; unsigned ver; unsigned long edits; } fin_of;
  unsigned char fin_calls;   /* ...1 when a remove_const or a send names no name the record reads: no name is final */
  int runs_of, runs_ncls, nrun, *rend;  /* lr_run_points: the build/classes/hgen its bits are of, how many statements run code, each region's end */
  unsigned long runs_hgen;
  int *rinst;                /* ...from which statement on an object of each class may exist (lr_rta) */
  struct LrExt *ext; int *extix, next, cext, cextix;   /* the extents of the map's bodies (LrExt): [next] entries, by body node + 1 in extix[cextix]; made again with the run points (lr_run_points) */
  struct LrCRead { const char *name; int node; unsigned char opens; } *cread; int ncread;   /* ...the program's constant reads by name, where a closure's invoking calls are read (lr_const_reads), and */
  signed char creach;                                  /* ...whether the program reaches a constant past them (lr_const_reached, -1 not asked) */
  unsigned char ext_building;                          /* ...while lr_rta and lr_extents build them: a method body's version is not ordered yet (lr_version_order), and nothing reads a run point or an extent until they are done (lr_run_points) */
  int *rentry;               /* ...and each region's load (all three statements of region 0) */
  int *rmade;                /* ...by class + 1, the region that makes the class, 0 for none (lr_region_classes; NULL with one region) */
  unsigned char post;        /* ...whether anything may run after the load: the program has an exit handler (an at_exit call or an END, anywhere) or --ext-entry (lr_rta) */
  unsigned char defs_computed;          /* ...and whether the program makes or copies a method by a computed name */
  struct LrVers *vers; int nvers, cvers, *vers_head;
  struct LrValias { int hist, j, next; } *valias; int nvalias, cvalias;   /* the aliases of each name the histories hold (LrVers.alias) */
  /* elab_version_met's readers of each name, filed by the classes their
     self may be (lr_readers), made at its first ask after a walk and kept
     with the map while it is held */
  struct LrReader { const char *name; int node, key, next; unsigned char kind, sg, copy; } *rdr; int nrdr, crdr, *rdr_head; struct { int n; unsigned ver; } rdr_of;
  unsigned char rdr_anymaker;   /* ...and whether a maker or a send took a name no literal gives (lr_readers' anymaker) */
  int follow;                /* the aliases lr_class_of is following, to cap a chain */
  signed char *bread; int nbread;   /* [nbread] by def node: lr_def_block's reading + 3, 1 while it is read, 0 for not read yet */
  /* the program's entries that bar a body's version of their name (lr_body_forms), by name: made at the first ask
     while the walk records and again once it is done, of the nodes there are then (bform_n: their count + 1,
     negated while the walk records, 0 for none yet). An entry whose bar read a class the walk has not opened
     as not recorded is pending on that header (hdr): it bars while the header is unopened, and is asked again,
     once, at the first read after it opens (lr_bform_live), against the names the walk's index read (bnames) */
  struct LrBodyForm { const char *name, *via; int node, hdr; unsigned char attr, gone; } *bform; int nbform, bform_n;
  struct LrBodyNames *bnames; int bform_pend;
  /* the definer call lr_body_call_barred last read the names of (node + 1; 0: none), and whether one of them is
     implicitly private: a call's entries are asked one name at a time (lr_bform_live), and each ask read every
     name the call takes */
  int ipn_node, ipn_any;
  struct LrPWord { int node, cls, sg, side, vis, reach; unsigned char cside; } *pword; int npword, cpword;   /* the visibility words the walk made entries of that stop short of their names (lr_call), asked again once the bodies are ordered (lr_words_refine) */
  unsigned char *bown; int nbown;   /* [nbown] by node: a body's definer call every run of which defines on one class and side (lr_body_owner_fixed, set with the forms) */
  struct LrHeader *hdr; int nhdr, chdr, *hdr_head;   /* the class and module headers, in the order the walk reaches them (elab_header_class), and the class builders' calls and writes noted ahead of the walk (elab_builder_note) */
  ElabSurface *surf; int *surf_at;   /* elab_class_surface's, by class side: [2 * (cls + 1) + sg] .. [+ 1] */
  int *dscope, ndscope;      /* [ndscope] by node: the method scope the scope walk made of a def or define_method (elab_def_scope), 0 for none */
  int *ddef, nddef;          /* [nddef] by def node: a receiver-less def in an instance_eval frame, the class it defines on + 2 (LR_MAIN is -1) with bit 0 for its singleton; 0 for none (elab_def_definee) */
  int core[CORE_N];          /* every header with a core name as it registers (elab_header_opened), its index + 1; 0 before one; only Object, BasicObject, Module and Kernel are read (lr_core) */
};

static LoadRecord *lr_get(Compiler *c) {
  if (!c->lrec) {
    c->lrec = sp_xcalloc(1, sizeof *c->lrec);
    const char *e = getenv("SPINEL_ELAB_CHECK");
    c->lrec->check = e && *e && *e != '0';
  }
  return c->lrec;
}

/* reg: the scope walk registers each statement as the record reaches it
   (elab_program); otherwise the record alone is rebuilt (elab_fresh) */
typedef struct ElabWalk { Compiler *c; LoadRecord *r; unsigned char *entered; int region, rank, reg, share; } ElabWalk;

/* The map covers nodes [0, n): the ones made since join unplaced */
static void lr_fit(LoadRecord *r, int n) {
  if (n > r->ncap) {
    int cap = r->ncap ? r->ncap : 256;
    while (cap < n) cap *= 2;
    r->at = sp_xrealloc(r->at, sizeof(int) * (size_t)cap);
    r->bits = sp_xrealloc(r->bits, (size_t)cap);
    r->ncap = cap;
  }
  for (int id = r->n; id < n; id++) { r->at[id] = -2; r->bits[id] = 0; }
  if (n > r->n) r->n = n;
}

static void lr_record_upto(LoadRecord *r, int n);
static void lr_check_map(Compiler *c, const int *was, const unsigned char *wbits);
static void lr_check_class_ref(Compiler *c, int node, int ci);
static int lr_class_ref_at(Compiler *c, int node, int *core);
static int lr_named(Compiler *c, const char *name);

/* Statement `node` joins the record where the walk stands, *pos; pos then
   stands on its path (EP_SPINE), as statement e. Under the registration's
   walk, the statements before it are recorded first: the walk has passed
   them, and registered what they define. Its last statement is not known
   until the walk leaves it (elab_walk_leave): until then it completes
   after any point. */
static int lr_add(ElabWalk *w, int node, ElabPos *pos) {
  LoadRecord *r = w->r;
  if (w->reg) lr_record_upto(r, r->nst);
  SP_VEC_ENSURE(r->st, r->cst, r->nst + 1, 256);
  int k = r->nst++;
  r->st[k] = (LrStmt){ node, pos->file, w->region, pos->top < 0 ? k : pos->top, -1, pos->depth, pos->frame, w->reg ? INT_MAX : k, pos->rep, pos->may, pos->partial, pos->fmay, pos->fpartial, pos->kept, pos->list, pos->e };
  r->st[k].bmay = pos->bmay; r->st[k].blk = pos->blk; r->st[k].skip = pos->skip; r->st[k].unsure = pos->unsure;
  r->at[node] = k;
  pos->e = k; pos->top = r->st[k].top; pos->kind = EP_SPINE;
  /* a class header: a bare Object or Module method in its body is a call on
     the class. Under the registration's walk alone: a record a step ahead
     of it asks for is made while that step still reads the call bare. */
  if (w->reg && cb_walk_give_self(w->c, node)) lr_fit(r, w->c->nt->count);
  /* ...and a class_eval of a text in it is grafted here, as the body's statements */
  if (w->reg && sce_walk_frame(w->c, r->host, node)) lr_fit(r, w->c->nt->count);
  return k;
}

static int lr_defines(const LoadRecord *r, const char *name);
static int lr_literal_kind(NodeKind k);
static const char *lr_literal_class(NodeKind k);
static int lr_lazy_later(Compiler *c, int call);
static int lr_target_runs_block(Compiler *c, int call);
static int lr_reopen_answers(Compiler *c, const char *cls, const char *name);
static int lr_reopens_hold_methods(Compiler *c);

/* The name of the call a block given to call runs under: a send of a
   literal name is the call it sends (call_sent_name), as the lowering that
   rewrites it into that call makes it, so the record's frame and the tree
   after that pass read one call; a send of a computed name stays the send,
   whose block nothing places */
static const char *lr_block_call_name(const NodeTable *nt, int call) {
  if (nt_kind(nt, call) != NK_CallNode) return NULL;
  const char *sent = call_sent_name(nt, call, NULL);
  return sent ? sent : nt_str(nt, call, "name");
}

/* When the block of `call` runs, from the syntax alone (the receiver is
   not typed yet): ELAB_BLK_NOW before the call answers, for certain: a
   builtin iterator's (the iterator rows) on a literal of a builtin class
   no reopening of the program answers by that name (lr_reopen_answers),
   or instance_eval's and instance_exec's where no method of the
   program's may take the call (elab_ie_runs_block_now);
   ELAB_BLK_LATER not now, at a time the syntax does not tell
   (is_deferred_block_call: a Proc, a method body, a thread, at_exit,
   ...; with lazy, a builtin lazy chain's whose value
   leaves the expression unforced, lr_lazy_later); ELAB_BLK_ASSUMED taken
   to run before the call answers, as an iterator's name, class_eval and
   kin and a class builder's `Class.new(B) do` read, though a method of
   the program's the call reaches may keep the block (whether it does is
   the typed call target's fact); ELAB_BLK_UNKNOWN for any other call's (a
   program method may yield to it, or keep it). The record places a block
   by its answer with lazy 0: the forms is_deferred_block_call names run it
   later than their statement whatever the program does, and their calls
   see every def of the record. */
static int elab_block_when(Compiler *c, int call, int lazy) {
  const NodeTable *nt = c->nt;
  const char *nm = lr_block_call_name(nt, call);
  int rv = nm ? nt_ref(nt, call, "receiver") : -1;
  const char *rn = rv >= 0 && nt_kind(nt, rv) == NK_ConstantReadNode ? key_name(c, rv) : NULL;
  if (!nm) return ELAB_BLK_UNKNOWN;
  if (is_deferred_block_call(rn, nm) || (lazy && lr_lazy_later(c, call))) return ELAB_BLK_LATER;
  /* (instance_eval and instance_exec run the block once, before they answer, on any receiver: certainly where no
     method of the program's may take the call, as one of its own or method_missing could) */
  if (c->lrec && elab_ie_runs_block_now(c, nm)) return ELAB_BLK_NOW;
  if (is_eval_exec_family(nm) || is_class_builder(rn, nm)) return ELAB_BLK_ASSUMED;
  if (!iter_row_named(nm)) return ELAB_BLK_UNKNOWN;
  const char *lc = rv >= 0 ? lr_literal_class(nt_kind(nt, rv)) : NULL;
  return lc && c->lrec && !lr_reopen_answers(c, lc, nm) ? ELAB_BLK_NOW : ELAB_BLK_ASSUMED;
}

/* When the block of `node` (a call's, or an END's body, run at exit)
   runs: elab_block_when with the lazy chain, and for a call the record
   binds to a method of the program's, that method's reading of its block
   (lr_target_runs_block): at once for certain when its body runs the
   block only before it answers; a body that may keep it takes a builtin
   iterator's reading back to ELAB_BLK_ASSUMED. The record places a lazy
   chain's block by its call's name (lazy 0) and an END body at its
   statement: that a block does not run now does not tell that it runs
   after a later def (the chain may be forced before it, the program may
   exit before it), so the record binds no later def to its calls; only
   a run-time check can. */
int elab_block_runs(Compiler *c, int node) {
  if (nt_kind(c->nt, node) == NK_PostExecutionNode) return ELAB_BLK_LATER;
  int runs = elab_block_when(c, node, 1);
  if (runs != ELAB_BLK_NOW && runs != ELAB_BLK_UNKNOWN) return runs;
  int t = lr_target_runs_block(c, node);
  return t > 0 ? ELAB_BLK_NOW : t < 0 && runs == ELAB_BLK_NOW ? ELAB_BLK_ASSUMED : runs;
}

/* Is call a builtin lazy enumerator's whose block runs only once the chain
   is forced: a lazy-returning call (is_lazy_chain_name) on a chain of them
   from a `lazy` the program does not define, whose value leaves the
   expression with no call forcing it there (`.first`, `.to_a`, `.each { }`:
   any other name taking it as receiver)? Climbed by the value edges
   (vp_climb: parentheses, `begin`, a branch, a write's value), it leaves
   as a statement's dropped value, an argument handed on, a jump's value or
   a method's answer; any other use keeps the reading that it runs now.
   A chain name the program defines somewhere (a reopened
   Enumerator::Lazy#map, say) may run the block as it is called, so the
   chain is not known to be later either. */
static int lr_lazy_chain_call(const LoadRecord *r, const char *name, int *ambig) {
  if (!is_lazy_chain_name(name)) return 0;
  if (!r) return 1;
  if (lr_defines(r, name)) return 0;
  if (r->names_any || r->nanon) {
    if (!ambig) return 0;
    *ambig = 1;
  }
  return 1;
}
static int lr_lazy_later(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const LoadRecord *r = c->lrec;
  int lz = 0, ambig = 0;
  if (!lr_lazy_chain_call(r, nt_str(nt, call, "name"), &ambig)) return 0;
  for (int v = nt_ref(nt, call, "receiver"); !lz && v >= 0 && nt_kind(nt, v) == NK_CallNode; v = nt_ref(nt, v, "receiver")) {
    const char *nm = nt_str(nt, v, "name");
    if (is_lazy_name(nm)) {
      if (!r || !lr_defines(r, nm)) { lz = 1; if (r && (r->names_any || r->nanon)) ambig = 1; }
      else lz = -1;
    }
    else if (!lr_lazy_chain_call(r, nm, &ambig)) return 0;
  }
  if (lz != 1) return 0;
  const int *par = comp_parent_map(c);
  for (int v = call;;) {
    VpUp up;
    VpUpKind k = vp_climb(nt, par, v, VPS_ALL | VP_WRITES, &up);
    if (k == VPU_DROPPED) return ambig ? -1 : 1;
    if (k != VPU_ENDED) return 0;   /* (a subtree a pass moved out of the tree too: the parent map names its old place) */
    NodeKind pk = nt_kind(nt, up.parent);
    if (pk == NK_CallNode && nt_ref(nt, up.parent, "receiver") == up.node) {
      if (!lr_lazy_chain_call(r, nt_str(nt, up.parent, "name"), &ambig)) return 0;
      v = up.parent;
      continue;
    }
    int leaves = pk == NK_ArgumentsNode || pk == NK_ProgramNode || pk == NK_ReturnNode || pk == NK_NextNode || pk == NK_BreakNode || vp_up_def(nt, &up) >= 0;
    return leaves ? (ambig ? -1 : 1) : 0;
  }
}

/* Does the block of `call` run as a class body (a frame): class_eval and
   the other eval and exec forms, a class builder's block? */
static int elab_opens_frame(const NodeTable *nt, int call) {
  const char *nm = nt_str(nt, call, "name");
  int rv = nt_ref(nt, call, "receiver");
  const char *rn = rv >= 0 && nt_kind(nt, rv) == NK_ConstantReadNode ? nt_key_name(nt, rv) : NULL;
  return nm && (is_eval_exec_family(nm) || is_class_builder(rn, nm));
}

/* A body that runs where it stands, at q: a statement list, a lone
   expression, which is a statement, or a body with rescue clauses (a
   BeginNode), whose parts are on the statement's path */
static ElabPos elab_body_pos(const NodeTable *nt, int b, ElabPos q) {
  NodeKind k = nt_kind(nt, b);
  if (k == NK_BeginNode) { q.kind = EP_SPINE; return q; }
  q.depth++;
  q.kind = k == NK_StatementsNode ? EP_LIST : EP_NEW;
  q.list = -1;
  return q;
}

/* A written value on the statement's path: a call's (its block), a
   require's (its file), or the parts of `x rescue y` */
static ElabPos elab_value_pos(const NodeTable *nt, int v, ElabPos q) {
  NodeKind k = nt_kind(nt, v);
  if (k == NK_CallNode || k == NK_RescueModifierNode || k == NK_LoadNode || k == NK_ParenthesesNode) q.kind = EP_SPINE;
  return q;
}

/* The writes whose value is placed where the write stands: a plain write's,
   and, with *may set, the value of `||=` and `&&=`, which may not run. */
int elab_write_value_kind(NodeKind k, int *may) {
  *may = 0;
  switch (k) {
    case NK_ConstantWriteNode: case NK_ConstantPathWriteNode: case NK_LocalVariableWriteNode:
    case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode: case NK_ClassVariableWriteNode:
      return 1;
    case NK_ConstantOrWriteNode: case NK_ConstantPathOrWriteNode: case NK_LocalVariableOrWriteNode:
    case NK_InstanceVariableOrWriteNode: case NK_GlobalVariableOrWriteNode: case NK_ClassVariableOrWriteNode:
    case NK_ConstantAndWriteNode: case NK_ConstantPathAndWriteNode: case NK_LocalVariableAndWriteNode:
    case NK_InstanceVariableAndWriteNode: case NK_GlobalVariableAndWriteNode: case NK_ClassVariableAndWriteNode:
      *may = 1;
      return 1;
    default: return 0;
  }
}

/* Where the load phase stands at child ch of node p, which stands at pp.
   On a statement's path: a class body, and the block of a call that runs
   it as one (class_eval and kin, a class builder), is a frame of its own,
   which the statement opened; a branch, a loop's body and a rescue clause
   may not run, nor may a case's branch past its first or a when's
   condition past its first, and the next arm of an elsif ladder or a
   rescue chain is on the path; a statement of a begin body with rescue
   clauses may not run, where a raise the rescue takes skips the rest of
   the body (a later statement of the body has run what it follows,
   lr_may_dominates), but for those ahead of the first that may raise what
   the clauses catch, which run whenever the begin does (prog_rescue_sure),
   and that first one, which runs maybe partly, its own statement lists
   answering again; a branch whose condition is a constant (`x if true`,
   nt_pred_const, which the scope walk folds too) runs whenever the
   condition is reached, and the arms after one that always runs never do,
   which the record keeps as may not run; a rescue clause that runs
   whenever its begin completes (prog_rescue_runs: a require of no file in
   the body raises) runs as such a branch does; a value written under
   `||=` / `&&=` or after `rescue` may not run, as the right side of `&&`
   and `||` does; a block run at once by a call the record does not know
   (a program method may yield to it, or keep it) may not run, and an
   iterator's may run partly (zero times, or several). */
/* Does class or module node p reopen a builtin class or module at the top
   level (`class Array`, no superclass), one that exists before any body
   of the program's runs? */
static int elab_builtin_reopen(Compiler *c, int p) {
  NodeKind k = nt_kind(c->nt, p);
  if ((!nt_is_class_or_mod_kind(k)) || (k == NK_ClassNode && nt_ref(c->nt, p, "superclass") >= 0)) return 0;
  const char *cn = class_def_key(c, p);
  return cn && !strstr(cn, "__") && (is_builtin_class_name(cn) || is_builtin_module_name(cn)) && !is_object_base_name(cn);
}
/* Does statement st surely leave the list it stands in, skipping the rest: a break, next, redo, retry or return, or
   a receiverless Kernel call that never returns (is_diverging_call: raise, throw, exit), one the program does not
   define (lr_named)? */
static int lr_stmt_leaves(Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, st);
  if (nt_is_jump(nt, st)) return 1;
  const char *nm = k == NK_CallNode && nt_ref(nt, st, "receiver") < 0 ? nt_str(nt, st, "name") : NULL;
  return nm && is_diverging_call(nm) && !lr_named(c, nm);
}
static int lr_block_count(Compiler *c, int call, int blk_now, int *sure);
ElabPos elab_child(Compiler *c, int p, int ch, const ElabPos *pp) {
  const NodeTable *nt = c->nt;
  ElabPos q = *pp;
  NodeKind k = nt_kind(nt, p);
  q.kind = EP_NODE; q.defer = 0; q.sure = 0;
  if (pp->e < 0 || ch < 0) return q;
  if (k == NK_DefNode) q.bits |= LR_LATE | LR_BODY, q.rescued = 0, q.blk = q.skip = q.unsure = 0;   /* (a body run later: prog_rescue_mark_in) */
  else if (k == NK_LambdaNode) q.bits |= LR_LATE, q.rescued = 0, q.blk = q.skip = q.unsure = 0;
  else if (k == NK_BlockNode && pp->defer) q.bits |= LR_LATE, q.rescued = 0;
  if (pp->kind == EP_LIST) {
    q.kind = EP_NEW; q.list = p;
    /* (a rescued begin's statement past those that run whenever the begin
       does, prog_rescue_sure: a raise may skip it; the first that may
       raise runs, maybe partly, and its own lists answer again) */
    int rs = q.rescued ? prog_rescue_sure(nt, ch) : PROG_RS_SURE;
    /* (counted from the frame in the begin's own frame only: a class body
       opened in the first that may raise runs whole, as one opened in
       any statement of the body does: LrStmt.fpartial, fmay) */
    if (rs != PROG_RS_SURE) q.partial = 1, q.fpartial |= q.rescued == 1;
    if (rs == PROG_RS_MAY) q.may = 1, q.fmay |= q.rescued == 1;
    if (rs != PROG_RS_STARTS) q.rescued = 0;
    /* (in an iterator's block, a statement ahead that surely leaves the list skips this one, one that may raise or
       leave it makes it unsure: ElabPos.skip, unsure) */
    int m = 0;
    const int *b = q.blk ? nt_arr(nt, p, "body", &m) : NULL;
    for (int i = 0; i < m && b[i] != ch && !q.skip; i++) {
      if (lr_stmt_leaves(c, b[i])) q.skip = 1;
      else if (!prog_stmt_quiet(nt, b[i])) q.unsure = 1;
    }
    return q;
  }
  int spine = pp->kind == EP_SPINE;
  if (!spine && k != NK_CallNode) return q;
  switch (k) {
    case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode:
      /* (a reopening of a builtin class, `if c; class Array`: the class is
         there whether or not the body runs, so a condition around the body
         is its defs' own, as one in the body is: LrStmt.bmay) */
      if (spine && ch == nt_ref(nt, p, "body")) { q.frame = pp->e; q.bmay = q.may && (elab_builtin_reopen(c, p) || nt_int(nt, p, "cond_reopen", 0)); q.fmay = q.fpartial = q.blk = q.skip = q.unsure = 0; if (q.rescued) q.rescued = 2; return elab_body_pos(nt, ch, q); }
      break;
    case NK_PreExecutionNode: case NK_EnsureNode:
      if (spine && ch == nt_ref(nt, p, "statements")) return elab_body_pos(nt, ch, q);
      break;
    case NK_ParenthesesNode: case NK_BlockNode:
      if (spine && ch == nt_ref(nt, p, "body")) return elab_body_pos(nt, ch, q);
      break;
    case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: case NK_WhenNode: case NK_InNode: case NK_RescueNode:
    case NK_WhileNode: case NK_UntilNode: case NK_ForNode: {
      /* a condition's constant predicate: whether its statements, and its
         else, run whenever the condition is reached */
      int pc = nt_is_cond_kind(k) ? nt_pred_const(nt, nt_ref(nt, p, "predicate")) : -1;
      int then_runs = k == NK_IfNode ? pc == 1 : k == NK_UnlessNode ? pc == 0 :
                      k == NK_RescueNode ? prog_rescue_runs(nt, p) == 1 : k == NK_ElseNode && pp->sure;
      if (spine && ch == nt_ref(nt, p, "statements")) {
        if (!then_runs) q.may = q.fmay = 1;
        if (nt_is_loop_kind(k)) q.rep = pp->e;
        return elab_body_pos(nt, ch, q);
      }
      if (spine && (((k == NK_IfNode || k == NK_RescueNode) && ch == nt_ref(nt, p, "subsequent")) ||
                    (k == NK_UnlessNode && ch == nt_ref(nt, p, "else_clause")))) {
        q.kind = EP_SPINE;
        /* the next arm is reached only when this one's predicate fails: for
           sure where it is a constant false; an else then runs */
        int falls = k == NK_IfNode ? pc == 0 : k == NK_UnlessNode && pc == 1;
        if (!falls && k != NK_RescueNode) q.may = q.fmay = 1;
        q.sure = falls && nt_kind(nt, ch) == NK_ElseNode;
      }
      /* a when's condition past its first runs only when those before it fail */
      if (spine && k == NK_WhenNode) {
        int nw = 0; const int *wc = nt_arr(nt, p, "conditions", &nw);
        if (nw && ch != wc[0] && ch != nt_ref(nt, p, "statements")) q.may = q.fmay = 1;
      }
      break;
    }
    case NK_CaseNode: case NK_CaseMatchNode: {   /* its branches and its else */
      if (!spine || ch == nt_ref(nt, p, "predicate")) break;
      q.kind = EP_SPINE;
      /* (a branch past the first is reached only when the ones before it
         fail: its conditions may not run) */
      int nb = 0; const int *b = nt_arr(nt, p, "conditions", &nb);
      if (!nb || ch != b[0]) q.may = q.fmay = 1;
      break;
    }
    case NK_BeginNode:
      if (spine && ch == nt_ref(nt, p, "statements")) {
        if (nt_ref(nt, p, "rescue_clause") >= 0) {
          q.rescued = 1;
          q.rep = pp->e;   /* `retry` runs it again */
        }
        return elab_body_pos(nt, ch, q);
      }
      if (spine) q.kind = EP_SPINE;   /* its rescue clauses, else and ensure */
      break;
    case NK_AndNode: case NK_OrNode:   /* the right side runs only if the left decides so: a lone expression, which may not run */
      if (spine && ch == nt_ref(nt, p, "right")) { q.may = q.fmay = 1; return elab_body_pos(nt, ch, q); }
      break;
    case NK_RescueModifierNode:
      if (!spine) break;
      if (ch == nt_ref(nt, p, "rescue_expression")) q.may = q.fmay = 1;
      return elab_value_pos(nt, ch, q);
    case NK_CallNode: {
      if (ch != nt_ref(nt, p, "block") || nt_kind(nt, ch) != NK_BlockNode) break;
      int runs = elab_block_when(c, p, 0);
      if (runs == ELAB_BLK_LATER) { q.defer = 1; break; }
      /* An immediate block keeps its call's point in an expression too;
         only a call that may keep the block leaves its body unplaced. */
      if (!spine) { q.defer = runs == ELAB_BLK_UNKNOWN; break; }
      q.kind = EP_SPINE;
      if (runs == ELAB_BLK_UNKNOWN) q.may = q.fmay = q.kept = 1;
      if (elab_opens_frame(nt, p)) { q.frame = pp->e; q.fmay = q.fpartial = q.bmay = q.blk = q.skip = q.unsure = 0; if (q.rescued) q.rescued = 2; break; }
      q.partial = q.fpartial = q.blk = 1; q.rep = pp->e;   /* an iterator's: zero times, or several */
      /* (by its row's run count: surely no time skips its body, not surely once makes it unsure, a `&.` call's too) */
      int sure, cnt = lr_block_count(c, p, runs == ELAB_BLK_NOW, &sure);
      if (cnt == LR_CNT_ZERO) q.skip = 1;
      else if (!sure || nt_safe_nav(nt, p)) q.unsure = 1;
      break;
    }
    default: {
      int may;
      if (spine && elab_write_value_kind(k, &may) && ch == nt_ref(nt, p, "value")) {
        if (may) q.may = q.fmay = 1;
        return elab_value_pos(nt, ch, q);
      }
      break;
    }
  }
  return q;
}

/* Does ref `ref` of node id run after the node's arrays: a case's else,
   after its branches, and a begin's ensure, after its else? (The bridge
   keeps Prism's field order, which lists them earlier.) */
int elab_ref_last(const NodeTable *nt, int id, int ref) {
  NodeKind k = nt_kind(nt, id);
  return ref >= 0 && (((k == NK_CaseNode || k == NK_CaseMatchNode) && ref == nt_ref(nt, id, "else_clause")) ||
                      (k == NK_BeginNode && ref == nt_ref(nt, id, "ensure_clause")));
}

/* Under the registration's walk, node id of the statement pos stands in
   takes that statement's point at its first visit, for a query while the
   walk runs; the climb places it again after the walk (elab_points_walk).
   0 for a node of a statement's own visited before, whose subtree is. */
static int lr_place(LoadRecord *r, int id, const ElabPos *pos) {
  if (r->at[id] == -2) { r->at[id] = pos->e; r->bits[id] = pos->bits; return 1; }
  return pos->kind != EP_NODE;
}

static void elab_file(ElabWalk *w, int f, const ElabPos *site);

/* The file a require at `id`, standing at pos, places (prog_site_places),
   entered where the walk is: its statements follow the require's and share
   the rank of the top-level statement holding it. */
static void elab_site_file(ElabWalk *w, int id, const ElabPos *pos) {
  int t = prog_site_places(w->c, id);
  if (t < 0 || w->entered[t]) return;
  int share = w->share;
  w->share = 1;
  elab_file(w, t, pos);
  w->share = share;
}
/* ...as the scope walk reaches it, in the registration's walk */
void elab_walk_site(Compiler *c, int id, const ElabPos *pos) {
  LoadRecord *r = c->lrec;
  if (r && r->walk && pos->kind != EP_NODE) elab_site_file(r->walk, id, pos);
}

/* The statements at node id, which stands at pos, in the order they run:
   id itself when pos makes it one (a subtree two lists share joins once),
   then those its parts lead to (elab_child) */
static void elab_walk(ElabWalk *w, int id, ElabPos pos) {
  const NodeTable *nt = w->c->nt;
  int e = -1;
  if (id < 0) return;
  if (pos.kind == EP_NEW) {
    if (w->r->at[id] != -2) return;
    e = lr_add(w, id, &pos);
  }
  else if (w->reg && !lr_place(w->r, id, &pos)) return;
  int nr = nt_num_refs(nt, id), na = nt_num_arrs(nt, id);
  for (int pass = 0; pass < 3; pass++) {   /* the refs, the arrays, the refs that run last */
    for (int i = 0; pass != 1 && i < nr; i++) {
      int ch = nt_ref_at(nt, id, i);
      if (elab_ref_last(nt, id, ch) != (pass == 2)) continue;
      ElabPos q = elab_child(w->c, id, ch, &pos);
      if (q.kind != EP_NODE || w->reg) elab_walk(w, ch, q);
    }
    for (int i = 0; pass == 1 && i < na; i++) {
      int m = 0;
      const int *v0 = nt_arr_at(nt, id, i, &m);
      /* the children as the loop begins, copied: a graft under the walk (a
         class_eval text's statements, the copies a builtin's site takes at
         the top level) may move the array, and the walk visits what it saw */
      int vbuf[64], *v = m <= 64 ? vbuf : sp_xmalloc(sizeof(int) * (size_t)m);
      if (!v) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
      memcpy(v, v0, sizeof(int) * (size_t)m);
      for (int j = 0; j < m; j++) {
        ElabPos q = elab_child(w->c, id, v[j], &pos);
        if (q.kind != EP_NODE || w->reg) elab_walk(w, v[j], q);
      }
      if (v != vbuf) free(v);
    }
  }
  if (!w->reg && nt_kind(nt, id) == NK_LoadNode && pos.kind != EP_NODE) elab_site_file(w, id, &pos);
  if (e >= 0) w->r->st[e].last = w->r->nst - 1;
}

/* Under the registration's walk (elab_program), the scope walk enters
   node ch at *pos: a statement joins the record (lr_add) and its index is
   returned, for elab_walk_leave; any other node takes its statement's
   point (lr_place); a subtree two lists share, entered again, is entered
   with the record off (e -1, as a walk outside it). */
int elab_walk_enter(Compiler *c, int ch, ElabPos *pos) {
  LoadRecord *r = c->lrec;
  if (!r || !r->walk || ch < 0 || (pos->e < 0 && pos->kind != EP_NEW)) return -1;
  lr_fit(r, c->nt->count);
  if (pos->kind != EP_NEW) { lr_place(r, ch, pos); return -1; }
  if (r->at[ch] == -2) return lr_add(r->walk, ch, pos);
  pos->kind = EP_NODE; pos->e = -1;
  return -1;
}

/* ...and leaves it: statement e completes with the last one its bodies ran */
void elab_walk_leave(Compiler *c, int e) {
  if (e >= 0) c->lrec->st[e].last = c->lrec->nst - 1;
}

/* The host a form the registration's walk runs splices through, while
   the walk runs; NULL otherwise */
struct HostStep *elab_walk_host(Compiler *c) {
  LoadRecord *r = c->lrec;
  return r && r->walk ? r->host : NULL;
}

/* A form at statement node old, which the walk has entered and has not
   passed (nothing recorded of it yet), spliced node with in its place:
   with takes old's statement, at old's point; the statements spliced
   after it join as the walk reaches them, at its position. 0 when old is
   no such statement. */
int elab_walk_replace(Compiler *c, int old, int with) {
  LoadRecord *r = c->lrec;
  if (!r || !r->walk || old < 0 || old >= r->n || with < 0) return 0;
  int k = r->at[old];
  if (k < r->frontier || k >= r->nst || r->st[k].node != old) return 0;
  lr_fit(r, c->nt->count);
  r->st[k].node = with;
  r->at[with] = k;
  r->at[old] = -2;
  return 1;
}

/* The statement list statement node is an element of (LrStmt.list), and
   in *frame the header of the class or module body around it (-1: main's
   top level); -1 when node is no statement of the record */
int elab_stmt_list(Compiler *c, int node, int *frame) {
  LoadRecord *r = c->lrec;
  int k = r && node >= 0 && node < r->n ? r->at[node] : -1;
  if (k < 0 || k >= r->nst || r->st[k].node != node) return -1;
  if (frame) *frame = r->st[k].frame >= 0 ? r->st[r->st[k].frame].node : -1;
  return r->st[k].list;
}

/* The statements under node id, which stands at pos, that the scope walk
   does not enter (a part it handles wholesale), joined as elab_walk joins
   them */
void elab_walk_rest(Compiler *c, int id, ElabPos pos) {
  LoadRecord *r = c->lrec;
  if (!r || !r->walk || id < 0 || (pos.e < 0 && pos.kind != EP_NEW)) return;
  lr_fit(r, c->nt->count);
  elab_walk(r->walk, id, pos);
}

/* The parts of node p, which stands at *pp, each where elab_child puts
   it, its refs and then its arrays: fn(ud, ch, q) answers whether to go
   into ch, from q, which it may change. A part that is the statement's own
   (EP_NODE) may not run where it would not on the statement's path (a
   branch of `c ? a : b`, the right side of `&&`): it takes the may, fmay,
   partial and fpartial the path would give it. */
typedef int (*ElabPartFn)(void *ud, int ch, ElabPos *q);
static void elab_parts(Compiler *c, int p, const ElabPos *pp, ElabPartFn fn, void *ud) {
  const NodeTable *nt = c->nt;
  int nr = nt_num_refs(nt, p), na = nt_num_arrs(nt, p);
  for (int i = 0; i < nr + na; i++) {
    int m = 1, one = i < nr ? nt_ref_at(nt, p, i) : -1;
    const int *v = i < nr ? &one : nt_arr_at(nt, p, i - nr, &m);
    for (int j = 0; j < m; j++) {
      if (v[j] < 0) continue;
      ElabPos q = elab_child(c, p, v[j], pp);
      if (q.kind == EP_NODE) {
        ElabPos on = *pp;
        on.kind = EP_SPINE;
        on = elab_child(c, p, v[j], &on);
        q.may = on.may; q.fmay = on.fmay; q.partial = on.partial; q.fpartial = on.fpartial;
      }
      if (fn(ud, v[j], &q)) elab_parts(c, v[j], &q, fn, ud);
    }
  }
}

/* The requires under `stmt` (a top-level statement, or the tree of one),
   and whether the load phase's walk reaches each where it stands -- not in
   a method, a lambda or a block kept to run later, and not in a part it
   does not enter (an argument, an operand): fn(ud, load, in_place), with
   ELAB_SITE_SURE set in in_place where it also runs whenever the statement
   does, under no condition and in no iterator's block or rescued body. The
   same elab_child the walk asks, from a position made up for the
   statement; a lone statement's parts are on its path. */
typedef struct { const NodeTable *nt; void (*fn)(void *, int, int); void *ud; } ElabSites;
static int elab_site_part(void *ud, int id, ElabPos *q) {
  const ElabSites *s = ud;
  if (q->kind == EP_NEW) q->kind = EP_SPINE;
  if (nt_kind(s->nt, id) == NK_LoadNode) {
    int place = q->kind != EP_NODE && !(q->bits & LR_LATE);
    int sure = place && !q->may && !q->fmay && !q->partial && !q->fpartial && !q->defer;
    s->fn(s->ud, id, place | (sure ? ELAB_SITE_SURE : 0));
  }
  return 1;
}
void elab_load_sites(Compiler *c, int stmt, void (*fn)(void *ud, int load, int in_place), void *ud) {
  ElabPos at = { .e = 0, .top = -1, .frame = -1, .rep = -1, .list = -1, .kind = EP_NEW };
  ElabSites s = { c->nt, fn, ud };
  if (stmt >= 0 && elab_site_part(&s, stmt, &at)) elab_parts(c, stmt, &at, elab_site_part, &s);
}

/* File f's top level, entered at its load: its root, its BEGIN blocks (run
   first, when the file loads), then its statements, each placed file right
   after the statement that loads it. Under the registration's walk, the
   scope walk enters each statement in the file's scope, as it runs. A file
   a nested require places (prog_site_places) is entered where the walk
   reaches that require, in the region it stands in: its statements share
   the rank of the top-level statement holding the require (w->share), and
   run as the require does (`site`: it may not run, or run partly). */
static void elab_file(ElabWalk *w, int f, const ElabPos *site) {
  Compiler *c = w->c;
  const NodeTable *nt = c->nt;
  int root = nt_root(nt, f), st = prog_root_stmts(c, f), n = 0, sc = c->file_scope[f];
  w->entered[f] = 1;
  if (root < 0 || w->r->at[root] != -2) return;
  if (w->reg) {   /* the file's root and statement list, as a walk of the root claims them */
    c->nscope[root] = sc; c->node_cbody[root] = -1;
    if (st >= 0) { c->nscope[st] = sc; c->node_cbody[st] = -1; }
  }
  ElabPos at = { .e = -1, .file = f, .top = -1, .frame = -1, .rep = -1, .list = -1, .kind = EP_NEW }, rp = at;
  at.list = st;   /* the top-level statements are the elements of the root's list */
  if (site) { at.may = rp.may = at.fmay = rp.fmay = site->may; at.partial = rp.partial = at.fpartial = rp.fpartial = site->partial; }
  int e = lr_add(w, root, &rp);
  w->r->st[e].last = e;
  w->r->st[e].rank = w->region == 0 ? (w->share ? w->rank : w->rank++) : -1;
  if (st >= 0) w->r->at[st] = e;
  /* the list is read again at each step: a form the walk runs splices
     into it, and what it puts after a statement is reached next */
  for (int k = 0;; k++) {
    const int *vs = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    if (!vs || k >= n) break;
    int v = vs[k];
    if (v < 0 || nt_kind(nt, v) != NK_PreExecutionNode) continue;
    if (w->reg) walk_scope_stmt(c, v, k, sc, at);
    else elab_walk(w, v, at);
  }
  for (int k = 0;; k++) {
    const int *vs = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    if (!vs || k >= n) break;
    int v = vs[k];
    if (v < 0) continue;
    if (nt_kind(nt, v) != NK_PreExecutionNode) {
      int seen = w->r->at[v] != -2;   /* a statement two lists share joins once */
      /* (a top-level `K.include(M)` the record takes: M's hook fires after
         it, as after a body's own include, spliced next in the list) */
      if (w->reg) { walk_scope_stmt(c, v, k, sc, at); if (!seen && st >= 0) elab_fire_after(c, st, k); }
      if (seen) continue;
      if (!w->reg) elab_walk(w, v, at);
    }
    int s = w->r->at[v];
    if (s >= 0 && w->r->st[s].top == s) w->r->st[s].rank = w->region == 0 ? (w->share ? w->rank : w->rank++) : -1;
    int t = prog_ordered_load(c, v);
    if (t >= 0 && !w->entered[t]) elab_file(w, t, site);
  }
}

/* Is a node under parent p one that runs later than p's statement: under
   a method, a lambda, or a block kept to run later (elab_block_when)? */
static int lr_defers(Compiler *c, const int *par, int p) {
  NodeKind k = nt_kind(c->nt, p);
  return k == NK_DefNode || k == NK_LambdaNode || (k == NK_BlockNode && par[p] >= 0 && elab_block_when(c, par[p], 0) == ELAB_BLK_LATER);
}

/* The record's statements, walked from the roots (reg: by the scope walk,
   registering as it goes), then every other node's point */
static void elab_points_walk(Compiler *c, int reg) {
  double t0 = sp_timing_now();
  LoadRecord *r = lr_get(c);
  const NodeTable *nt = c->nt;
  int nroots = nt_nroots(nt);
  ElabWalk w = { c, r, sp_xcalloc((size_t)nroots, 1), 0, 0, reg, 0 };
  if (!w.entered) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  r->n = 0; r->nst = 0; r->nregion = 1;
  lr_fit(r, nt->count);
  if (reg) r->walk = &w;
  elab_file(&w, 0, NULL);
  for (int f = 1; f < nroots; f++)   /* the files no load places, a region each */
    if (!w.entered[f] && nt_root(nt, f) >= 0) { w.region = r->nregion++; elab_file(&w, f, NULL); }
  r->walk = NULL;
  if (reg) t0 = sp_timing_now();   /* the walk is the registration's; the map's own cost from here */
  lr_fit(r, nt->count);
  r->ver = nt->version;
  r->base_ver = nt->version - nt->str_swap_ver;
  r->built_str_clean = nt->nstr_swaps == 0;
  const int *par = comp_parent_map(c);
  int n = r->n;
  /* a node the walk placed at its first visit is placed again by the
     climb, as a rebuild places it; check mode compares the two */
  int *was = reg && r->check ? sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1)) : NULL;
  unsigned char *wbits = was ? sp_xmalloc((size_t)(n ? n : 1)) : NULL;
  if (was) { memcpy(was, r->at, sizeof(int) * (size_t)n); memcpy(wbits, r->bits, (size_t)n); }
  for (int id = 0; reg && id < n; id++)
    if (r->at[id] < 0 || r->st[r->at[id]].node != id) { r->at[id] = -2; r->bits[id] = 0; }
  int *stack = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1));
  /* The rest from their nearest walked statement, up each node's parent:
     the parent map's, unless no file's root reaches that one (a node a
     desugaring left hung nowhere still holds the child it shares with its
     replacement), then the one the walk down from the roots first reaches
     the node through. */
  int *up = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1));
  unsigned char *live = sp_xcalloc((size_t)(n ? n : 1), 1);
  int sp = 0;
  for (int f = 0; f < nroots; f++) {
    int rt = nt_root(nt, f);
    if (rt >= 0 && rt < n && !live[rt]) { live[rt] = 1; up[rt] = par[rt]; stack[sp++] = rt; }
  }
  while (sp > 0) {
    int p = stack[--sp], nr = nt_num_refs(nt, p), na = nt_num_arrs(nt, p);
    for (int i = 0; i < nr + na; i++) {
      int m = 1, one = i < nr ? nt_ref_at(nt, p, i) : -1;
      const int *v = i < nr ? &one : nt_arr_at(nt, p, i - nr, &m);
      for (int j = 0; j < m; j++)
        if (v[j] >= 0 && v[j] < n && !live[v[j]]) { live[v[j]] = 1; up[v[j]] = p; stack[sp++] = v[j]; }
    }
  }
  for (int id = 0; id < n; id++)
    if (!live[id] || par[id] < 0 || live[par[id]]) up[id] = par[id];
  /* Reuse the reachability scratch for the part's kind and defer bit,
     so the climb asks the same placement rule as the walk. */
  for (int id = 0; id < n; id++) live[id] = (unsigned char)((r->at[id] >= 0 ? EP_SPINE : EP_NODE) << 1);
  for (int id = 0; id < n; id++) {
    int s = 0, a = id;
    while (r->at[a] == -2 && up[a] >= 0) { stack[s++] = a; a = up[a]; }
    if (r->at[a] == -2) r->at[a] = -1;
    while (s > 0) {
      int b = stack[--s], p = up[b];
      r->at[b] = r->at[p];
      ElabPos pos = { .e = r->at[p], .kind = live[p] >> 1, .defer = live[p] & 1, .bits = r->bits[p] };
      pos = elab_child(c, p, b, &pos);
      live[b] = (unsigned char)((pos.kind << 1) | pos.defer);
      r->bits[b] = (unsigned char)pos.bits;
    }
  }
  if (was) lr_check_map(c, was, wbits);
  free(was); free(wbits);
  free(r->up); r->up = up; r->nup = n;
  /* (the registration's walk leaves another part on the nodes it placed
     as it went than a rebuild's: no extension from it, the next build is
     in full) */
  free(r->kd); r->kd = reg ? NULL : live; r->kd_roots = nroots;
  free(r->kd_root_ids);
  r->kd_root_ids = sp_xmalloc(sizeof(int) * (size_t)(nroots ? nroots : 1));
  for (int f = 0; f < nroots; f++) r->kd_root_ids[f] = nt_root(nt, f);
  if (reg) free(live);
  free(stack); free(w.entered);
  nt_elab_watch((NodeTable *)nt);
  r->builds++;
  if (sp_timing_on()) r->ms += sp_timing_now() - t0;
}

/* The parents the record's points were climbed from: the call plan's
   frame's inside it (elab_plan_enter), else the last build's, which covers
   every node the record holds: one a pass or the registration's walk made
   since that build has the tree's parent. With no build, the tree's where
   tree is set, else none. */
static const int *lr_par(Compiler *c, int tree) {
  LoadRecord *r = c->lrec;
  if (r->plan_depth) return r->plan_par;
  if (r->up && r->nup < r->n) {
    const int *par = comp_parent_map(c);
    r->up = sp_xrealloc(r->up, sizeof(int) * (size_t)r->n);
    for (int id = r->nup; id < r->n; id++) r->up[id] = par[id];
    r->nup = r->n;
  }
  return r->up ? r->up : tree ? comp_parent_map(c) : NULL;
}

/* The record over nodes appended since its last full build, where none of
   the nodes it was built over changed and none of them became the child of
   an appended one (the table's elab watch, elab_mark): the walk from the
   roots reaches what it reached, so the appended nodes alone are placed
   again, by the climb a rebuild runs (their parents may have changed since
   the last extension), from the parts the build left (kd). A swap the table
   made and undid (nt_node_swap_arr) is no change of those nodes. 0 where
   the record must be built again. */
static int lr_points_extend(Compiler *c, LoadRecord *r) {
  const NodeTable *nt = c->nt;
  int m = nt->elab_mark, n = nt->count;
  if (!r->at || !r->up || !r->kd || !r->built_str_clean || nt->nstr_swaps > 0 ||
      r->nup < m || r->n < m || n < m || nt->elab_touched || nt->elab_adopted) return 0;
  /* (nor one a root of which is appended, or whose roots changed: the walk starts from them) */
  if (nt_nroots(nt) != r->kd_roots) return 0;
  for (int f = 0; f < nt_nroots(nt); f++) if (nt_root(nt, f) != r->kd_root_ids[f]) return 0;
  double t0 = sp_timing_now();
  lr_fit(r, n);
  r->ver = nt->version;
  r->base_ver = nt->version - nt->str_swap_ver;
  r->built_str_clean = nt->nstr_swaps == 0;
  const int *par = comp_parent_map(c);
  int *up = sp_xrealloc(r->up, sizeof(int) * (size_t)(n ? n : 1));
  unsigned char *kd = sp_xrealloc(r->kd, (size_t)(n ? n : 1));
  int *stack = sp_xmalloc(sizeof(int) * (size_t)(n - m + 1));
  for (int id = m; id < n; id++) { r->at[id] = -2; r->bits[id] = 0; up[id] = par[id]; kd[id] = (unsigned char)(EP_NODE << 1); }
  for (int id = m; id < n; id++) {
    int s = 0, a = id;
    while (r->at[a] == -2 && up[a] >= 0) { stack[s++] = a; a = up[a]; }
    if (r->at[a] == -2) r->at[a] = -1;
    while (s > 0) {
      int b = stack[--s], p = up[b];
      r->at[b] = r->at[p];
      ElabPos pos = { .e = r->at[p], .kind = kd[p] >> 1, .defer = kd[p] & 1, .bits = r->bits[p] };
      pos = elab_child(c, p, b, &pos);
      kd[b] = (unsigned char)((pos.kind << 1) | pos.defer);
      r->bits[b] = (unsigned char)pos.bits;
    }
  }
  free(stack);
  r->n = n; r->up = up; r->kd = kd; r->nup = n;
  r->builds++; r->extends++;
  if (sp_timing_on()) r->ms += sp_timing_now() - t0;
  return 1;
}

static int elab_swaps_harmless(const NodeTable *nt, const LoadRecord *r) {
  for (int i = 0; i < nt->nstr_swaps; i++) {
    const NtStrSwap *s = &nt->str_swaps[i];
    if (s->id < 0 || s->id >= r->n || nt_kind(nt, s->id) != NK_CallNode || !sp_streq(s->key, "name")) return 0;
    /* Inside a method body (LR_BODY), elab_walk never enters and the climb's
       elab_child only inspects a CallNode's name when it carries a block. */
    if (!(r->bits[s->id] & LR_BODY) || nt_ref(nt, s->id, "block") >= 0) return 0;
  }
  return 1;
}
/* The record as of the table's current nodes: rebuilt when they changed,
   except while the registration's walk makes it */
static LoadRecord *elab_fresh(Compiler *c) {
  LoadRecord *r = lr_get(c);
  const NodeTable *nt = c->nt;
  if (!r->walk && !r->plan_depth && r->hold == 2 && r->at && r->up && r->kd && nt->count > r->n) {
    /* Held (e.g. during codegen emission): existing statements do not move, so
       only place newly appended nodes by climbing their parents. */
    int m = r->n, n = nt->count;
    lr_fit(r, n);
    const int *par = comp_parent_map(c);
    int *up = sp_xrealloc(r->up, sizeof(int) * (size_t)n);
    unsigned char *kd = sp_xrealloc(r->kd, (size_t)n);
    int *stack = sp_xmalloc(sizeof(int) * (size_t)(n - m + 1));
    for (int id = m; id < n; id++) { r->at[id] = -2; r->bits[id] = 0; up[id] = par[id]; kd[id] = (unsigned char)(EP_NODE << 1); }
    for (int id = m; id < n; id++) {
      int s = 0, a = id;
      while (r->at[a] == -2 && up[a] >= 0) { stack[s++] = a; a = up[a]; }
      if (r->at[a] == -2) r->at[a] = -1;
      while (s > 0) {
        int b = stack[--s], p = up[b];
        r->at[b] = r->at[p];
        ElabPos pos = { .e = r->at[p], .kind = kd[p] >> 1, .defer = kd[p] & 1, .bits = r->bits[p] };
        pos = elab_child(c, p, b, &pos);
        kd[b] = (unsigned char)((pos.kind << 1) | pos.defer);
        r->bits[b] = (unsigned char)pos.bits;
      }
    }
    free(stack);
    r->n = n; r->up = up; r->kd = kd; r->nup = n;
    return r;
  }
  if (!r->walk && !r->plan_depth && r->hold != 2 && (!r->at || r->n != nt->count || r->ver != nt->version)) {
    if (r->at && r->n == nt->count && r->built_str_clean && !nt->elab_touched && !nt->elab_adopted &&
        (nt->version - nt->str_swap_ver) == r->base_ver && elab_swaps_harmless(nt, r)) {
      r->ver = nt->version;
      return r;
    }
    if (!lr_points_extend(c, r)) elab_points_walk(c, 0);
    else if (r->check) {
      /* (SPINEL_ELAB_CHECK: the build the extension stands for, compared) */
      int n = r->n;
      int *at = sp_xmalloc(sizeof(int) * (size_t)n), *up = sp_xmalloc(sizeof(int) * (size_t)n);
      unsigned char *bits = sp_xmalloc((size_t)n), *kd = sp_xmalloc((size_t)n);
      memcpy(at, r->at, sizeof(int) * (size_t)n); memcpy(up, r->up, sizeof(int) * (size_t)n);
      memcpy(bits, r->bits, (size_t)n); memcpy(kd, r->kd, (size_t)n);
      elab_points_walk(c, 0);
      int bad = r->n != n;
      /* (not the nodes a swap holds out of the tree: nothing reads them until
         it puts them back, where they stand as the extension left them) */
      int ntodo = 0;
      unsigned char *out = sp_xcalloc((size_t)(n ? n : 1), 1);
      int *todo = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1));
      /* (each node marked as it is queued, so the list holds each once) */
      for (int i = 0; i < c->nt->nelab_out; i++) {
        int x = c->nt->elab_out[i];
        if (x >= 0 && x < n && !out[x]) { out[x] = 1; todo[ntodo++] = x; }
      }
      while (ntodo > 0) {
        int x = todo[--ntodo];
        for (int i = 0, nr = nt_num_refs(c->nt, x); i < nr; i++) {
          int ch = nt_ref_at(c->nt, x, i);
          if (ch >= 0 && ch < n && !out[ch]) { out[ch] = 1; todo[ntodo++] = ch; }
        }
        for (int i = 0, na = nt_num_arrs(c->nt, x); i < na; i++) {
          int m = 0; const int *ids = nt_arr_at(c->nt, x, i, &m);
          for (int j = 0; j < m; j++) if (ids[j] >= 0 && ids[j] < n && !out[ids[j]]) { out[ids[j]] = 1; todo[ntodo++] = ids[j]; }
        }
      }
      free(todo);
      for (int id = 0; !bad && id < n; id++)
        if (!out[id] && (at[id] != r->at[id] || bits[id] != r->bits[id] || up[id] != r->up[id] || kd[id] != r->kd[id])) {
          fprintf(stderr, "spinel-elab-check: extension differs at node %d: at %d/%d bits %d/%d up %d/%d kd %d/%d\n", id, at[id], r->at[id],
                  bits[id], r->bits[id], up[id], r->up[id], kd[id], r->kd[id]);
          bad = 1;
        }
      free(at); free(up); free(bits); free(kd); free(out);
      if (bad) abort();
    }
  }
  if (r->hold == 1 && !r->walk && !r->plan_depth) r->hold = 2;
  return r;
}

/* While held, the map is made at the first question and then kept as it
   is, whatever the table's nodes become: a pass that rewrites nodes as it
   asks (desugar_engine_branches folds a guard to true or false, which
   moves no statement; register_extends copies method bodies, which stand
   at no point) answers every question from the program as it was read,
   instead of rebuilding the map after each rewrite. A hold does not nest:
   releasing it ends it, so there is one holder at a time (the guard fold
   of desugar_engine_branches, or register_extends). */
void elab_hold(Compiler *c, int on) {
  lr_get(c)->hold = on ? 1 : 0;
}

/* ---- the call plan's frame ----
   Which version a call binds to is the call plan's decision (call_target),
   made from the record's facts about the call: its point, the def whose
   body holds it, whether it runs whenever that body runs, and the points
   of the histories' entries. The passes ask it again and again, and append
   nodes between the asks, so a map rebuilt per ask made each such pass
   quadratic in the program (#10422). The facts are decided once instead:
   the first ask copies the map and its parent map, and every later ask
   reads that copy (elab_plan_enter). A node appended since takes the facts
   of the node it was first linked under (nt_origin), as the climb would
   place it there, and a copy (a clone) the facts of the node it copies,
   whose place it takes. A clone that asked the map as it is rebuilt the
   map whenever a node had been appended since its last ask: a Rails
   program's runtime-name sends make a clone of each call per name, and
   desugar_builtin_method_obj, which appends a wrapper between its asks,
   rebuilt the map hundreds of times a round. SPINEL_ELAB_CHECK asks each
   call's version of the map as it is too (elab_check_version). The run
   points (lr_run_points: each statement's run bits, each region's end, and
   lr_rta's first statements) are facts of one map's statement numbers, so
   they swap with it: the frame and the live map each make their own. */
static void lr_plan_swap(LoadRecord *r) {
  struct LrPlan live = { r->st, r->nst, r->cst, r->at, r->bits, r->n, r->ncap, r->nregion, r->runs_of, r->runs_ncls, r->nrun, r->rend, r->rinst, r->rentry, r->rmade, r->runs_hgen, r->ext, r->extix, r->next, r->cext, r->cextix };
  r->st = r->plan.st; r->nst = r->plan.nst; r->cst = r->plan.cst; r->at = r->plan.at;
  r->bits = r->plan.bits; r->n = r->plan.n; r->ncap = r->plan.ncap; r->nregion = r->plan.nregion;
  r->runs_of = r->plan.runs_of; r->runs_ncls = r->plan.runs_ncls; r->runs_hgen = r->plan.runs_hgen;
  r->nrun = r->plan.nrun; r->rend = r->plan.rend; r->rinst = r->plan.rinst;
  r->rentry = r->plan.rentry; r->rmade = r->plan.rmade; r->ext = r->plan.ext; r->extix = r->plan.extix; r->next = r->plan.next; r->cext = r->plan.cext;
  r->cextix = r->plan.cextix;
  r->plan = live;
}
static void *lr_dup(const void *v, size_t sz) {
  void *d = sp_xmalloc(sz ? sz : 1);
  if (sz) memcpy(d, v, sz);
  return d;
}
/* Inside the frame: node id, appended since the copy, placed where it was
   first linked, or where the node it copies is; past a chain of 64 such
   links the map as it is answers */
static int lr_plan_place(Compiler *c, int id, int depth) {
  LoadRecord *r = c->lrec;
  if (id < r->n && r->at[id] != -2) return 1;
  char how = 0; int a = 0, k = 0; unsigned pass = 0;
  int o = depth < 64 ? nt_origin(c->nt, id, &how, &a, &pass, &k) : -1;
  if (o < 0 || !lr_plan_place(c, o, depth + 1)) return 0;
  int cap = r->ncap, n0 = r->n;
  lr_fit(r, id + 1);
  if (r->ncap != cap) r->plan_par = sp_xrealloc(r->plan_par, sizeof(int) * (size_t)r->ncap);
  for (int i = n0; i < r->n; i++) r->plan_par[i] = -1;
  if (how == 'c') {   /* a clone stands where the node it copies stands */
    r->at[id] = r->at[o]; r->bits[id] = r->bits[o]; r->plan_par[id] = r->plan_par[o];
    return 1;
  }
  r->at[id] = r->at[o]; r->plan_par[id] = o;
  r->bits[id] = (unsigned char)(((r->bits[o] & LR_LATE) || lr_defers(c, r->plan_par, o) ? LR_LATE : 0) |
                                ((r->bits[o] & LR_BODY) || nt_kind(c->nt, o) == NK_DefNode ? LR_BODY : 0));
  return 1;
}
/* Swaps the frame in for call_target's questions about call id: 1 when it
   did (elab_plan_leave swaps it out), 0 for a node the copy cannot place,
   which is asked of the map as it is */
int elab_plan_enter(Compiler *c, int id) {
  LoadRecord *r = lr_get(c);
  /* (while the registration's walk makes the map there is none to copy:
     the asks read the map as the walk has made it so far) */
  if (r->walk) return 0;
  if (!r->plan_made) {
    elab_fresh(c);
    r->plan.st = lr_dup(r->st, sizeof *r->st * (size_t)r->nst); r->plan.nst = r->plan.cst = r->nst;
    r->plan.at = lr_dup(r->at, sizeof(int) * (size_t)r->ncap);
    r->plan.bits = lr_dup(r->bits, (size_t)r->ncap);
    r->plan.n = r->n; r->plan.ncap = r->ncap; r->plan.nregion = r->nregion; r->plan.runs_of = -1;
    r->plan_par = lr_dup(lr_par(c, 0), sizeof(int) * (size_t)r->n);
    r->plan_par = sp_xrealloc(r->plan_par, sizeof(int) * (size_t)r->ncap);
    r->plan_made = 1;
  }
  if (!r->plan_depth) lr_plan_swap(r);
  r->plan_depth++;
  if (lr_plan_place(c, id, 0)) return 1;
  elab_plan_leave(c);
  return 0;
}
void elab_plan_leave(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!--r->plan_depth) lr_plan_swap(r);
}

/* The statement entry of node's point in record r as it stands: NULL for
   a node in a method body, a lambda or a block run later; region -1 under
   no file */
static const LrStmt *lr_stmt_of(const LoadRecord *r, int node) {
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  return e < 0 || (r->bits[node] & LR_LATE) ? NULL : &r->st[e];
}

/* The body in a value (LrNbody) of the innermost class or module that node is in, climbing from node up to top (its
   statement's node) without crossing a block, a lambda, a def or a `class << self`, with *i the index of the statement
   of that body node is in; NULL for none. */
static struct LrNbody *lr_nbody(LoadRecord *r, int node, int make);
static const int *lr_body_stmts(const NodeTable *nt, int body, int *n, int *one);
static const struct LrNbody *lr_nbody_stmt(Compiler *c, int node, int top, int *i) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int v = node; par && v >= 0 && v < r->n && v != top && par[v] >= 0; v = par[v]) {
    int p = par[v], k = nt_kind(nt, p) == NK_StatementsNode ? par[p] : p;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_BlockNode || pk == NK_LambdaNode || pk == NK_DefNode || pk == NK_SingletonClassNode) break;
    if (k < 0 || !nt_is_class_or_mod_kind(nt_kind(nt, k)) || class_def_body(nt, k) != (p == k ? v : p)) continue;
    const struct LrNbody *b = lr_nbody(r, k, 0);
    int n = 0, one;
    const int *st = b ? lr_body_stmts(nt, class_def_body(nt, k), &n, &one) : NULL;
    for (int j = 0; st && j < n; j++)
      if (st[j] == v) { *i = j; return b; }
    break;
  }
  return NULL;
}

/* The frame facts s (node's statement's) gives node where node is in a statement of a body in a value the record
   placed (lr_nested_body): those the statement has as a top-level body's (elab_child into a class body), in buf. The
   body opened runs whole (fpartial, blk) where the blocks around its statement surely run it, and the statement may run
   partly after one of the body, or behind a part of its statement, that may raise in a rescued begin (partial; its
   versions are may ones of LR_MAY_IN, lr_nested_body). A form in a placed body is inside the same loop as its
   statement, so the statement's loop facts (fmay, rep) are the form's own. Else s. The readers that decide whether an
   entry is applied or may not have run ask it (lr_applied, lr_open_make, lr_may_not_have_run, elab_point_partial, a
   mixin's record, the word reach); the point readers keep the statement. */
static const LrStmt *lr_form_facts(Compiler *c, int node, const LrStmt *s, LrStmt *buf) {
  LoadRecord *r = c->lrec;
  int i = -1;
  const struct LrNbody *b = s && r->nnbf ? lr_nbody_stmt(c, node, s->node, &i) : NULL;
  if (!b || i >= b->nf) return s;
  unsigned char f = r->nbf[b->f + i];
  *buf = *s;
  if (f & LR_NF_OPENS) buf->fpartial = buf->blk = 0;
  if (f & LR_NF_PARTIAL) buf->partial = 1;
  return buf;
}
/* ...of node's statement in the record as it stands (lr_stmt_of) */
static const LrStmt *lr_form_stmt(Compiler *c, int node, LrStmt *buf) {
  return lr_form_facts(c, node, lr_stmt_of(c->lrec, node), buf);
}

/* The point at which node's statement runs; region -1 (no point) for a
   node in a method body, a lambda or a block run later, or under no file. */
LoadPoint elab_point_of(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  const LrStmt *s = lr_stmt_of(r, node);
  return s ? (LoadPoint){ s->region, (int)(s - r->st), node } : (LoadPoint){ -1, -1, -1 };
}

/* Does the registration apply an entry (LrDef, LrMixin) recorded under
   condition may at statement s as the load phase ends: 0 for one with no
   point (s NULL, or of region -1) unless its body is one the walk does
   not place (unplaced), or that may run partly in its class body (in an
   iterator's block or a begin body with rescue clauses there: a body
   opened in one runs whole, LrStmt.fpartial); 1 for one it applies; 2 for
   one under a condition in its class body (one around the body is the
   body's), whose visibility alone it applies (lr_applied) */
static int lr_stmt_applied(const LrStmt *s, int unplaced, int may) {
  if (s && s->region < 0) s = NULL;
  if ((!s && !unplaced) || (s && s->fpartial)) return 0;
  return may && s && (s->fmay || !s->may) ? 2 : 1;
}

/* lr_stmt_applied for def node def (or a define_method) at s: one in a
   top-level reopening under a condition of a class that is there either
   way (LrStmt.bmay) is one under a condition of its body, 2, where the
   conditional-defs pass left it to the record (cond_lone); one it made an
   arm of its dispatcher is defined whenever the body runs, as before */
static int lr_def_applied(Compiler *c, int def, const LrStmt *s, int unplaced, int may) {
  int a = lr_stmt_applied(s, unplaced, may);
  return a == 1 && s && s->region >= 0 && s->bmay && nt_int(c->nt, def, "cond_lone", 0) ? 2 : a;
}

/* The point from which node can run: its statement's, and for a node in a
   method body, a lambda or a block run later, that of the statement that
   defines or makes it, which runs first. Region -1 under no file. */
LoadPoint elab_point_from(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  return e < 0 ? (LoadPoint){ -1, -1, -1 } : (LoadPoint){ r->st[e].region, e, -1 };
}

/* The point at which node's statement completes: the last statement of
   the bodies it runs (a class body, a block run at once in its value), or
   its own. Region -1 where elab_point_of has no point. */
LoadPoint elab_point_done(Compiler *c, int node) {
  LoadPoint p = elab_point_of(c, node);
  return p.region < 0 ? p : (LoadPoint){ p.region, c->lrec->st[p.seq].last, -1 };
}

/* Is node in a method body, which runs only when the method is called? */
int elab_in_method_body(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  return node >= 0 && node < r->n && (r->bits[node] & LR_BODY);
}

/* Does node's statement run only under a condition (a branch, a loop body,
   a rescue clause)? */
int elab_point_may(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  return e >= 0 && r->st[e].may;
}
int elab_mixin_may(Compiler *c, const LrMixin *m) {
  return m->may || elab_point_may(c, m->node);
}

/* Does node's statement run at once if at all but maybe not whole (in an
   iterator's block, or a begin body with rescue clauses, where a raise skips
   the rest), or node's own in a placed body's statement (lr_form_facts)? */
int elab_point_partial(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  LrStmt f;
  return e >= 0 && lr_form_facts(c, node, &r->st[e], &f)->partial;
}

/* PROG_BEFORE / AFTER / SAME, or UNKNOWN for two regions or no point. */
int elab_cmp(LoadPoint a, LoadPoint b) {
  if (a.region < 0 || b.region < 0 || a.region != b.region) return PROG_UNKNOWN;
  return a.seq == b.seq ? PROG_SAME : a.seq < b.seq ? PROG_BEFORE : PROG_AFTER;
}

/* The place prog_order reads (analyze_program.c): node's file (-1 under no
   file's root) and the rank of the top-level statement holding it (-1 in a
   file the load graph does not place). */
void elab_top_place(Compiler *c, int node, int *file, int *rank) {
  LoadRecord *r = elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  *file = e >= 0 ? r->st[e].file : -1;
  *rank = e >= 0 && r->st[e].region == 0 ? r->st[r->st[e].top].rank : -1;
}

/* The record's order of two nodes: by the points of their statements
   (a method body's nodes at its def's), node ids within one statement. */
int elab_order(Compiler *c, int a, int b) {
  if (a == b) return PROG_SAME;
  LoadRecord *r = elab_fresh(c);
  int ea = a >= 0 && a < r->n ? r->at[a] : -1, eb = b >= 0 && b < r->n ? r->at[b] : -1;
  if (ea < 0 || eb < 0 || ea == eb) return a < b ? PROG_BEFORE : PROG_AFTER;
  if (r->st[ea].region != r->st[eb].region) return PROG_UNKNOWN;
  return ea < eb ? PROG_BEFORE : PROG_AFTER;
}

/* prog_sort's key in the record's order: the statement's seq, a node
   under no file last. */
long long elab_sort_key(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  return ((long long)(e >= 0 ? e : INT_MAX) << 32) | (unsigned)node;
}

/* ---- the histories ----
   elab_program records each definition at its statement as the load phase
   runs them, in seq order, in the frame its statement's body opens: the
   class (or singleton class) a class body, `class << x` or class_eval
   block runs in, main's at a file's top level. */
/* An answer the record stores as it records a statement, from the
   histories as they stand there, which a file in a later region may change
   (lr_settle_regions): a form's "runs program code" (SET_RUNS), whether a
   call runs code the record cannot follow (SET_OPAQUE), an alias's
   visibility taken from its target's (SET_ALIAS: name, the visibility
   without one in vis0). cls and sg: the frame the statement runs in. */
enum { SET_RUNS, SET_OPAQUE, SET_ALIAS };
typedef struct LrSettle { int fam, node, cls, sg, may, vis0; const char *name; } LrSettle;
static void lr_settle_add(LoadRecord *r, int fam, int node, int cls, int sg, int may, int vis0, const char *name);
static void lr_settle_regions(Compiler *c);
static int lr_form_answer(Compiler *c, int node, int cls, int sg);
/* a: class, or -2 - ElabVar; b: singleton; nlink: the next method history
   of the same name (lr_vers_index); open: the history's end-of-load version
   may be a later one than the last the load phase surely applies
   (elab_history_open); late: lr_late_make's late bit of the history, 1
   no, 2 yes, 3 not asked */
typedef struct LrHist { int a, b; unsigned hash; char *name; LrDef *v; int n, cap, next, nlink; unsigned char open, late; } LrHist;
/* sup: the superclass the first header naming one names, as resolved
   there (has_sup); LR_UNKNOWN_CLASS when it is not a class the record knows */
typedef struct LrClass { LrOpen *open; int nopen, copen; LrMixin *mix; int nmix, cmix, sup, sup_ref; unsigned char has_sup, unheld, vconst, auto_computed; } LrClass;   /* vconst: a header in a value wrote its constant (lr_nested_header) */   /* unheld: the module is mixed onto a receiver the record holds no class of (an object, `o.extend M`) */
/* LR_NEW: a header's entity names a new class; LR_LATER_ALIAS: one an
   alias written after it reopens until N2b; LR_BUILTIN: it reopens a
   builtin, the class registration names (LrHeader.want) */
enum { LR_BUCKETS = 4096, LR_MAIN = -1, LR_UNKNOWN_CLASS = -2, LR_LATER = -3, LR_NEW = -4, LR_LATER_ALIAS = -5, LR_BUILTIN = -6 };

/* The program's reopening of core class k (CORE_*) registered so far:
   LR_UNKNOWN_CLASS before its header */
static int lr_core(const LoadRecord *r, int k) {
  return r && r->core[k] ? r->core[k] - 1 : LR_UNKNOWN_CLASS;
}
/* the histories that are not a method's or a variable's: a frame's bare
   visibility words, keyed by the frame's node; the code a class's body ran
   that the record cannot follow, keyed as a constant owner; and whether a
   definition form runs code of the program's, keyed by its node (vis: the
   answer, lr_form_runs); whether a def's body defines or writes anything
   when it runs, keyed by the def (vis: the answer, lr_body_defines); and
   whether the record holds a def in a method body as the version that
   body makes, keyed by the def (vis: the answer, lr_body_held) */
enum { LR_KEY_VIS = -5, LR_KEY_OPAQUE = -6, LR_KEY_RUNS = -7, LR_KEY_DEFINES = -8, LR_KEY_AUTO = -9,
       LR_KEY_CONST = -2 - ELAB_CONST,   /* a constant's history, keyed as the variables' (ElabVar) are */
       LR_KEY_EITHER = -10,   /* a lookup's only: an owner's constant, else its registration, as CRuby's table holds both */
       LR_KEY_HELD = -11 };
/* Is key a the memo of an answer (LR_KEY_RUNS, LR_KEY_DEFINES,
   LR_KEY_HELD): a history keyed by a node, holding no entry of the
   program's, which a walk over the histories passes over? */
static int lr_key_memo(int a) {
  return a == LR_KEY_RUNS || a == LR_KEY_DEFINES || a == LR_KEY_HELD;
}

static void *lr_grow(void *v, int *cap, int n, size_t sz) {
  if (n < *cap) return v;
  *cap = *cap ? *cap * 2 : 8;
  v = sp_xrealloc(v, sz * (size_t)*cap);
  return v;
}

static unsigned lr_hash_raw(int a, int b, const char *name) {
  unsigned h = (unsigned)a * 31u + (unsigned)b * 7u;
  for (const char *q = name; *q; q++) h = h * 33u + (unsigned char)*q;
  return h;
}
static unsigned lr_hash(int a, int b, const char *name) {
  return lr_hash_raw(a, b, name) % LR_BUCKETS;
}

/* The history heads, LR_BUCKETS at first, made again 4 times as many once
   the histories are twice as many as the heads: a lookup, which most often
   misses (a constant read asks every lexical scope and ancestor), walks a
   chain of about one, whatever the program's size */
static void lr_hist_heads(LoadRecord *r, int n, int relink) {
  free(r->hhead);
  r->hhead = sp_xmalloc(sizeof(int) * (size_t)n);
  r->nhbuckets = n;
  for (int k = 0; k < n; k++) r->hhead[k] = -1;
  unsigned mask = (unsigned)(n - 1);
  for (int i = 0; relink && i < r->nhist; i++) {
    unsigned h = r->hist[i].hash & mask;
    r->hist[i].next = r->hhead[h];
    r->hhead[h] = i;
  }
}

static LrHist *lr_hist(LoadRecord *r, int a, int b, const char *name, int make) {
  if (!name || !r->hhead) return NULL;
  unsigned rh = lr_hash_raw(a, b, name);
  unsigned h = rh & (unsigned)(r->nhbuckets - 1);
  for (int i = r->hhead[h]; i >= 0; i = r->hist[i].next)
    if (r->hist[i].hash == rh && r->hist[i].a == a && r->hist[i].b == b && sp_streq(r->hist[i].name, name))
      return &r->hist[i];
  if (!make) return NULL;
  r->hist = lr_grow(r->hist, &r->chist, r->nhist, sizeof *r->hist);
  LrHist *x = &r->hist[r->nhist];
  *x = (LrHist){ a, b, rh, sp_xstrdup(name), NULL, 0, 0, r->hhead[h], -1, 0, 0 };
  if (!x->name) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  r->hhead[h] = r->nhist++;
  r->hgen++;
  if (r->nhist >= r->nhbuckets) lr_hist_heads(r, r->nhbuckets * 4, 1);
  return x;
}

/* The entries changed (one made, one dropped): the by-name index, the late and
   open bits and elab_class_surface's are of the entries before */
static void lr_entries_changed(LoadRecord *r) {
  r->nentries++; r->hgen++;
  free(r->surf); free(r->surf_at); r->surf = NULL; r->surf_at = NULL;
}

static void lr_version(LoadRecord *r, int a, int b, const char *name, LrDef d) {
  LrHist *x = lr_hist(r, a, b, name, 1);
  if (!x) return;
  if (d.target) d.target = sp_xstrdup(d.target);
  x->v = lr_grow(x->v, &x->cap, x->n, sizeof *x->v);
  x->v[x->n++] = d;
  if ((r->anon_busy || r->ndask) && lr_key_memo(a)) {   /* (lr_anon_defines' and lr_body_defines' journal) */
    r->anon_jr = lr_grow(r->anon_jr, &r->canon_jr, r->nanon_jr, sizeof *r->anon_jr);
    r->anon_jr[r->nanon_jr].a = a; r->anon_jr[r->nanon_jr].b = b; r->anon_jr[r->nanon_jr].name = name;
    r->nanon_jr++;
  }
  lr_entries_changed(r);
}

/* cls's history (LR_MAIN: main's, Object's), NULL for a class the record
   does not hold (one registration made after the walk) */
static LrClass *lr_class(LoadRecord *r, int cls) {
  return cls >= LR_MAIN && cls + 1 < r->ncls ? &r->cls[cls + 1] : NULL;
}

/* Body node's entry among the bodies in a value (LoadRecord.nb), made when make; NULL for none */
static struct LrNbody *lr_nbody(LoadRecord *r, int node, int make) {
  if (node < 0) return NULL;
  if (node < r->nnb_of && r->nb_of[node]) return &r->nb[r->nb_of[node] - 1];
  if (!make) return NULL;
  if (node >= r->nnb_of) {
    int n = node + 1 > r->n ? node + 1 : r->n;
    r->nb_of = sp_xrealloc(r->nb_of, sizeof(int) * (size_t)n);
    memset(r->nb_of + r->nnb_of, 0, sizeof(int) * (size_t)(n - r->nnb_of));
    r->nnb_of = n;
  }
  r->nb = lr_grow(r->nb, &r->cnb, r->nnb, sizeof *r->nb);
  r->nb[r->nnb] = (struct LrNbody){ node, 0, -1, 0, 0, BVIS_PUBLIC, 0 };
  r->nb_of[node] = ++r->nnb;
  return &r->nb[r->nnb - 1];
}
/* ...and a version body b (an index in nb) recorded placed of name on class a's side sg: its history joins b's */
static void lr_nbody_note(LoadRecord *r, int b, int a, int sg, const char *name) {
  const LrHist *h = lr_hist(r, a, sg, name, 0);
  int hi = h ? (int)(h - r->hist) : -1;
  if (hi < 0 || (r->nb[b].h >= 0 && r->nbh[r->nb[b].h].hist == hi)) return;   /* (the same history as the last: a def written twice) */
  r->nbh = lr_grow(r->nbh, &r->cnbh, r->nnbh, sizeof *r->nbh);
  r->nbh[r->nnbh] = (struct LrNbodyH){ hi, b, r->nb[b].h };
  r->nb[b].h = r->nnbh++;
}

/* A class or module header the scope walk reached: the class registration
   opened there (cls, LR_UNKNOWN_CLASS for none); and, for a header of the
   load phase, its entity as CRuby's `class X` finds it: the class whose
   own constants hold its name (owner) and the name (leaf), what was there
   before the header (found, the write or header the record holds, -1 for
   none) as elab_const_own_at answered (verdict), and the class that names
   (want): the found header's class, LR_UNKNOWN_CLASS for an alias or one
   not known, LR_NEW for a new class. The map also keys a class builder's
   call, and the constant write holding it, by what the builder makes
   (builder, EB_*; EB_NONE on a header) and the class node of a run-time
   class's site (site, -1 for none): such an entry opens no class
   (cls and want LR_UNKNOWN_CLASS), so the header readers answer it as a
   node they hold nothing for. */
typedef struct LrHeader { int node, cls, owner, verdict, found, want, next; char *leaf; unsigned char builder; int site_def; } LrHeader;

static LrCheck *lr_family(LoadRecord *r, const char *reader);
static void lr_node_desc(Compiler *c, int id, char *buf, size_t sz);

static LrHeader *lr_header(LoadRecord *r, int node, int make) {
  if (!r->hdr_head) {
    if (!make) return NULL;
    r->hdr_head = sp_xmalloc(sizeof(int) * LR_BUCKETS);
    for (int b = 0; b < LR_BUCKETS; b++) r->hdr_head[b] = -1;
  }
  unsigned h = (unsigned)node % LR_BUCKETS;
  for (int i = r->hdr_head[h]; i >= 0; i = r->hdr[i].next) if (r->hdr[i].node == node) return &r->hdr[i];
  if (!make) return NULL;
  r->hdr = lr_grow(r->hdr, &r->chdr, r->nhdr, sizeof *r->hdr);
  r->hdr[r->nhdr] = (LrHeader){ node, LR_UNKNOWN_CLASS, LR_UNKNOWN_CLASS, ELAB_UNKNOWN, -1, LR_UNKNOWN_CLASS, r->hdr_head[h], NULL, EB_NONE, -1 };
  r->hdr_head[h] = r->nhdr;
  return &r->hdr[r->nhdr++];
}

/* Does the header at node reopen a builtin (LR_BUILTIN)? */
static int lr_header_builtin(LoadRecord *r, int node) {
  const LrHeader *h = lr_header(r, node, 0);
  return h && h->want == LR_BUILTIN;
}

/* The node -> class map: the class header `node` opens, as registration
   decided it at the header; its entity's owner and leaf in *owner and
   *leaf when asked (LR_UNKNOWN_CLASS and NULL for a header that has none:
   one outside the load phase's walk) */
int elab_header_class(const Compiler *c, int node, int *owner, const char **leaf) {
  const LrHeader *h = c->lrec ? lr_header(c->lrec, node, 0) : NULL;
  if (owner) *owner = h ? h->owner : LR_UNKNOWN_CLASS;
  if (leaf) *leaf = h ? h->leaf : NULL;
  return h ? h->cls : LR_UNKNOWN_CLASS;
}

/* A frame's singleton flag: where its defs go and what its self is. In a
   `class << x` body (LR_FS_SCLASS) both are the singleton class. In an
   instance_eval or instance_exec block on a class (LR_FS_IEVAL) a def, an
   alias or an undef goes on the singleton class, but self is the class
   itself: a call on self there (include, prepend, attr_accessor,
   define_method, alias_method) is the class's own, as in CRuby. In such a
   block on a singleton class (LR_FS_IEVAL_SCLASS, `class << C;
   instance_eval { ... }`) self is that singleton class, and a def goes on
   the singleton class's own singleton, which the record does not hold.
   Where self is taken for an object (LR_FS_OBJECT, asked with self: an
   instance method's body, a define_method's block, an instance_eval or
   instance_exec block on a value that is no constant or self) there is no
   class: that last one is a guess (the value may be a class: a local,
   `self.class`), and the frame reads as "no class", as an unresolved
   receiver does. Which frame it stopped at, lr_body_frame's `at`, tells a
   define_method's block from the others. */
enum { LR_FS_NONE, LR_FS_SCLASS, LR_FS_IEVAL, LR_FS_IEVAL_SCLASS, LR_FS_OBJECT };

/* elab_program's state: each statement's frame class (fc) and singleton
   flag (fs), each frame's visibility state (vs) and each file's top
   level's (vmain) */
typedef struct ElabRec { Compiler *c; LoadRecord *r; int *fc; unsigned char *fs, *vs, *vmain; int cap; unsigned char unplaced; int nbody, cur, cfc; unsigned char cfs; int body; int vkey; unsigned char vans; unsigned char cut; } ElabRec;   /* cur: the statement being recorded, in the frame cfc / cfs; body: the def whose body makes the versions (LrDef.body); nbody: the forms are a body in a value's, placed at its statement (lr_nested_body), its index in LoadRecord.nb + 1; vkey, vans: the last answer of lr_body_def_version (node * 2 + sg + 1), which a definer call asks once for each name it defines */

/* The constant name a class or module header (or a read) names, as the
   program wrote it: a header keeps the name written beside the C name the
   walk registers it under (walk_class_c_name); a read the qualify passes
   renamed keeps the name it had (qc_orig_name). */
static const char *lr_written_name(const NodeTable *nt, int cp) {
  const char *o = nt_str(nt, cp, "qc_orig_name");
  return o ? o : nt_str(nt, cp, "name");
}

static int lr_const_at(Compiler *c, int node, const char *name, LoadPoint p, const LrDef **out, int key);
static int lr_const_in(Compiler *c, int cls, const char *name, LoadPoint p, int late, int top, const LrDef **out, int depth, int key);

static int lr_cref(Compiler *c, int e);
static int lr_search(Compiler *c, int cls, int sg, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth);
static int lr_named(Compiler *c, const char *name);
static const char *lr_const_written(const NodeTable *nt, int id);

/* The class a builder write makes at the write (`X = Class.new do`, `X =
   Struct.new(:a) do`, `k = Data.define(:a) do`), the node -> class map's
   (elab_rec_open, record_write_class); LR_UNKNOWN_CLASS for a write with
   no such block */
static int lr_builder_class(Compiler *c, int node) {
  if (class_def_builder(c->nt, node) < 0 && class_def_body(c->nt, node) < 0) return LR_UNKNOWN_CLASS;
  return elab_header_class(c, node, NULL, NULL);
}

/* ...asked by codegen, which emits the builder's block at its write */
int elab_builder_class(Compiler *c, int node) {
  int ci = c->lrec ? lr_builder_class(c, node) : LR_UNKNOWN_CLASS;
  return ci >= 0 ? ci : -1;
}

/* The name a receiverless `native_struct "Name", "sp_CStruct"` declaration
   writes as a constant of Object, NULL for any other node and for a
   qualified name ("IO::Buffer"), which the record leaves to its leaf */
static const char *lr_native_struct_name(const NodeTable *nt, int node) {
  if (nt_kind(nt, node) != NK_CallNode || nt_ref(nt, node, "receiver") >= 0) return NULL;
  const char *nm = nt_str(nt, node, "name");
  int an; const int *av = nt_call_args(nt, node, &an);
  if (!nm || !sp_streq(nm, "native_struct") || an < 2 || nt_kind(nt, av[0]) != NK_StringNode) return NULL;
  const char *name = vis_arg_name(nt, av[0]);
  return name && name[0] && !strchr(name, ':') ? name : NULL;
}

/* The class a constant's write or definition holds: a class or module
   header's (the node -> class map), a class builder's; an alias's, a
   write whose value is a constant reference (`A = Foo`, `A = M::Foo`),
   the class that reference names at the write's point, along a chain of
   aliases up to a cap; else none known. *core (when asked): the core
   class slot the chain ends in, as lr_class_ref_at gives it. */
static int lr_class_of(Compiler *c, const LrDef *d, int *core) {
  if (core) *core = -1;
  NodeKind k = d ? nt_kind(c->nt, d->node) : NK_NilNode;
  if (nt_is_class_or_mod_kind(k) || (d && class_def_builder(c->nt, d->node) >= 0))
    return elab_header_class(c, d->node, NULL, NULL);
  /* a `native_struct "Name", ...` declaration: the native class it declared
     (register_ffi_decls) */
  if (k == NK_CallNode && lr_native_struct_name(c->nt, d->node)) {
    for (int i = 0; i < c->nclasses; i++) if (c->classes[i].native_decl == d->node + 1) return i;
    return LR_UNKNOWN_CLASS;
  }
  if (k != NK_ConstantWriteNode) return LR_UNKNOWN_CLASS;
  int v = nt_ref(c->nt, d->node, "value");
  if (class_def_is_record_call(c->nt, v)) {   /* `S = Struct.new(:a)`, its block or none: the class made at the write */
    int ci = elab_header_class(c, d->node, NULL, NULL);
    return ci >= 0 ? ci : LR_UNKNOWN_CLASS;
  }
  NodeKind vk = v >= 0 ? nt_kind(c->nt, v) : NK_NilNode;
  LoadRecord *r = c->lrec;
  if ((!nt_is_const_ref_kind(vk)) || r->follow >= 16) return LR_UNKNOWN_CLASS;
  r->follow++;
  int ci = lr_class_ref_at(c, v, core);
  r->follow--;
  return ci == LR_LATER ? LR_UNKNOWN_CLASS : ci;   /* a later reference keeps the name it is written with, not the alias's */
}

static int lr_name_cmp(const void *a, const void *b);

/* Is name a builtin class or module that a header of the program reopens
   (lr_reopens_take)? Boot knows it before any statement runs; the program's
   class of it is made where the header stands. */
static int lr_reopened(const LoadRecord *r, const char *name) {
  return bsearch(&name, r->reopens, (size_t)r->nreopens, sizeof *r->reopens, lr_name_cmp) != NULL;
}

/* The class of a reference recorded before the header that makes it
   (LR_LATER, ref the reference): once made, kept in *cls; until then,
   LR_LATER, which the queries take as not known. LR_LATER comes only from
   elab_class_ref_at's builtin branch; ref keeps that written name, including
   through qualification (lr_written_name). */
static int lr_later(Compiler *c, int *cls, int ref) {
  if (*cls == LR_LATER) {
    int ci = comp_core_class(c, builtin_core_class_slot(lr_written_name(c->nt, ref)));
    if (ci >= 0) *cls = ci;
  }
  return *cls;
}

/* The class a constant reference names (a mixin's argument, `class << K`,
   `def K.m`, `K.class_eval`), resolved as CRuby does where it stands: a
   name through its lexical scopes and then the ancestors (lr_const_at), a
   path `A::B` in A and its ancestors, `::B` in Object's. A name the
   program defines nowhere it can reach is a core class's or module's, as
   registered: LR_LATER for one a later header of the program's makes a
   class (lr_reopened), which a mixin or a superclass keeps as a reference
   (lr_later). */
/* A read the tree spells bare that the program wrote `::X` (or
   `Object::X`): a desugar or the qualify pass made it bare where only
   Object's X can answer it, and left it root_anchored. It reads Object's
   constants, not the lexical scopes'. */
static int lr_root_read(const NodeTable *nt, int node) {
  return nt_kind(nt, node) == NK_ConstantReadNode && nt_int(nt, node, "root_anchored", 0);
}

/* *core (when asked): the slot of the core class the name is registered as,
   also through an alias of it, and -1 for any other. */
/* The native class a `native_struct "Par::Name"` declared, by the path
   it declared (ClassInfo.ruby_name_cache), when Par is a builtin's name; -1
   for none */
static int lr_native_qualified(Compiler *c, const char *par, const char *name) {
  if (!par || !name || !is_builtin_class_name(par)) return -1;
  size_t pl = strlen(par);
  for (int i = 0; i < c->nclasses; i++) {
    const ClassInfo *k = &c->classes[i];
    const char *q = k->ruby_name_cache;
    if (k->is_native_class && k->native_decl && q && !strncmp(q, par, pl) && q[pl] == ':' && q[pl + 1] == ':' && sp_streq(q + pl + 2, name))
      return i;
  }
  return -1;
}
/* The node whose place a read the record does not hold is asked at: the
   read itself when the walk placed it, else the node a pass made it from
   (nt_origin: the call it rewrote, the node it copied), up its chain. A
   constant a pass wrote is spelled where its source stood, so its name
   resolves in that source's lexical scope, at that source's point. */
static int lr_anchor(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  for (int d = 0; d < 8 && node >= 0; d++) {
    if (node < r->n && r->at[node] >= 0) return node;
    char how = 0; int a = 0, k = 0; unsigned ph = 0;
    int from = nt_origin(c->nt, node, &how, &a, &ph, &k);
    if (from < 0) return node;
    node = from;
  }
  return node;
}
static int lr_class_ref_at(Compiler *c, int node, int *core) {
  const NodeTable *nt = c->nt;
  const LrDef *d = NULL;
  NodeKind k = node >= 0 ? nt_kind(nt, node) : NK_NilNode;
  if (core) *core = -1;
  if (!nt_is_const_ref_kind(k)) return LR_UNKNOWN_CLASS;
  if (c->lrec->plan_depth) lr_plan_place(c, node, 0);
  const char *nm = lr_written_name(nt, node);
  int o, ci, pc = LR_MAIN, at = lr_anchor(c, node);
  if (k == NK_ConstantReadNode && !lr_root_read(nt, node)) o = lr_const_at(c, at, nm, elab_point_of(c, at), &d, LR_KEY_CONST);
  else {
    int par = k == NK_ConstantPathNode ? nt_ref(nt, node, "parent") : -1;
    LoadPoint p = elab_point_of(c, at);
    if (par >= 0) pc = lr_class_ref_at(c, par, NULL);
    /* a native class a binding declared under a builtin the program does
       not open (`native_struct "IO::Buffer"`): the class it declared */
    if (pc < LR_MAIN && par >= 0 && nt_kind(nt, par) == NK_ConstantReadNode) {
      int nc = lr_native_qualified(c, nt_str(nt, par, "name"), nm);
      if (nc >= 0) return nc;
    }
    if (pc < LR_MAIN) return LR_UNKNOWN_CLASS;
    o = lr_const_in(c, pc, nm, p, p.region < 0, pc == LR_MAIN, &d, 0, LR_KEY_CONST);
  }
  if (o == ELAB_YES) return lr_class_of(c, d, core);
  /* a name Object does not hold from the program: a core class's or module's */
  if (o == ELAB_NO && pc == LR_MAIN && (is_builtin_class_name(nm) || is_builtin_module_const_name(nm))) {
    int slot = builtin_core_class_slot(nm);
    if (core) *core = slot;
    if ((ci = comp_core_class(c, slot)) >= 0) return ci;
    if (lr_reopened(c->lrec, nm)) return LR_LATER;
  }
  return LR_UNKNOWN_CLASS;
}
/* Asked once the record is made, outside the call plan's frame: answered
   in a frame of its own (elab_plan_enter), so that a pass that moved or
   appended the node since gets the answer at its source position, and the
   map is not rebuilt per ask. A node the frame cannot place answers not
   known. SPINEL_ELAB_CHECK asks the map as it is too. */
/* The memo of elab_class_ref_at, kept while what it reads holds, as
   lr_rclass_memo's, and the node count: a frame places a node by the tree
   around it. */
static int *lr_cref_memo(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (!r->cref || r->cref_of.hgen != r->hgen || r->cref_of.shape != comp_class_shape_gen() || r->cref_of.nclasses != c->nclasses ||
      r->cref_of.nver != nt->version || r->cref_of.nedits != nt->edits || r->cref_of.count != nt->count) {
    free(r->cref);
    r->ncref = nt->count;
    r->cref = sp_xcalloc(2 * (size_t)r->ncref + 2, sizeof(int));
    r->cref_of.hgen = r->hgen; r->cref_of.shape = comp_class_shape_gen(); r->cref_of.nclasses = c->nclasses;
    r->cref_of.nver = nt->version; r->cref_of.nedits = nt->edits; r->cref_of.count = nt->count;
  }
  return r->cref;
}
int elab_class_ref_at(Compiler *c, int node, int *core) {
  LoadRecord *r = lr_get(c);
  if (!r->recorded || r->walk || r->plan_depth) return lr_class_ref_at(c, node, core);
  int *memo = !r->check && node >= 0 && node < c->nt->count ? lr_cref_memo(c) : NULL;
  if (memo && memo[2 * node]) {
    if (core) *core = memo[2 * node + 1] - 2;
    return memo[2 * node] + LR_BUILTIN - 1;
  }
  int framed = elab_plan_enter(c, node), ci = LR_UNKNOWN_CLASS, co = -1;
  if (framed) {
    ci = lr_class_ref_at(c, node, &co);
    elab_plan_leave(c);
  }
  if (core) *core = co;
  if (r->check) lr_check_class_ref(c, node, ci);
  /* (asked again: the answer's own asks can renew the memo under the one taken above; an unplaced node's unknown is not kept, since a later placement can answer it) */
  if (memo && framed && ci >= LR_BUILTIN && co >= -1 && (memo = lr_cref_memo(c)) && node < r->ncref) { memo[2 * node] = ci - LR_BUILTIN + 1; memo[2 * node + 1] = co + 2; }
  return ci;
}

static int lr_path_names_none(Compiler *c, int node, int *scope) {
  const NodeTable *nt = c->nt;
  const LrDef *d = NULL;
  int par = nt_ref(nt, node, "parent");
  if (par < 0 || !nt_is_const_ref_kind(nt_kind(nt, par))) return 0;
  int pc = lr_class_ref_at(c, par, NULL);
  /* (a builtin's scope holds constants the record does not list) */
  if (pc < 0 || pc >= c->nclasses || c->classes[pc].def_node < 0 || c->classes[pc].is_builtin_const ||
      is_builtin_class_name(c->classes[pc].name) || is_builtin_module_name(c->classes[pc].name)) return 0;
  const char *nm = lr_written_name(nt, node);
  if (!nm) return 0;
  LoadPoint p = elab_point_of(c, lr_anchor(c, node));
  if (lr_const_in(c, pc, nm, p, 1, 0, &d, 0, LR_KEY_EITHER) != ELAB_NO) return 0;
  /* a class's ancestors go on past Object to the modules Object includes
     (Kernel, a top-level include), whose constants a scoped read finds:
     settled only where Object's whole lookup, Kernel's among it, lacks
     the name too */
  if (!comp_class_is_module(c, &c->classes[pc])) {
    if (lr_const_in(c, LR_MAIN, nm, p, 1, 1, &d, 0, LR_KEY_EITHER) != ELAB_NO) return 0;
    int kk = comp_core_class(c, CORE_KERNEL);
    if (kk >= 0 && lr_const_in(c, kk, nm, p, 1, 0, &d, 0, LR_KEY_EITHER) != ELAB_NO) return 0;
  }
  /* (a path write of the name, `A::B::Err = v`, places it where the
     record's tables may not show: not settled) */
  static const NodeKind pw[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode,
                                 NK_ConstantPathOperatorWriteNode };
  for (int i = 0; i < 4; i++)
    NT_FOREACH_KIND(nt, pw[i], w) {
      int t = nt_ref(nt, w, "target");
      const char *tn = t >= 0 ? lr_written_name(nt, t) : NULL;
      if (tn && sp_streq(tn, nm)) return 0;
    }
  NT_FOREACH_KIND(nt, NK_ConstantPathTargetNode, t) {
    const char *tn = lr_written_name(nt, t);
    if (tn && sp_streq(tn, nm)) return 0;
  }
  /* (and one a desugar dropped, keeping its target: a self-alias
     `Other::Path::C = remove_const(:C)`) */
  NT_FOREACH_KIND(nt, NK_NilNode, w) {
    int t = (int)nt_int(nt, w, "dropped_target", -1);
    const char *tn = t >= 0 ? lr_written_name(nt, t) : NULL;
    if (tn && sp_streq(tn, nm)) return 0;
  }
  *scope = pc;
  return 1;
}
int elab_path_names_none(Compiler *c, int node, int *scope) {
  *scope = -1;
  if (node < 0 || node >= c->nt->count || nt_kind(c->nt, node) != NK_ConstantPathNode) return 0;
  LoadRecord *r = lr_get(c);
  if (!r->recorded || r->walk || r->plan_depth) return lr_path_names_none(c, node, scope);
  int ans = 0;
  if (elab_plan_enter(c, node)) {
    ans = lr_path_names_none(c, node, scope);
    elab_plan_leave(c);
  }
  return ans;
}

/* The classes the constant a read names may hold where the record cannot
   settle one, from the writes of the history its lookup ends in: a class
   header, or a write of a class or of a conditional of classes. Only for a
   read outside every class body, whose lookup is Object's alone; -1 for
   anything else (a write that is no class, one that cannot be placed, a
   history with none). */
typedef struct { Compiler *c; int *v; int n, cap, bad; } LrClassSet;
static void lr_cls_add(LrClassSet *s, int ci) {
  if (ci < LR_MAIN) { s->bad = 1; return; }
  for (int i = 0; i < s->n; i++) if (s->v[i] == ci) return;
  if (s->n == s->cap) s->v = sp_xrealloc(s->v, sizeof(int) * (size_t)(s->cap = s->cap ? 2 * s->cap : 4));
  s->v[s->n++] = ci;
}
/* a value position of a written value: a constant read naming a class is a
   candidate, anything else (a nil by absence, a call, a gave-up leaf) is not */
static int lr_value_leaf(const VpLeaf *leaf, void *ud) {
  LrClassSet *s = ud;
  NodeKind k = leaf->kind == VPK_EXPR ? nt_kind(s->c->nt, leaf->node) : NK_NONE;
  if (nt_is_const_ref_kind(k)) lr_cls_add(s, lr_class_ref_at(s->c, leaf->node, NULL));
  else s->bad = 1;
  return s->bad;
}
/* The class a constant read names wherever its lookup finds one, for its
   key: elab_class_ref_at's where the record settles it; else the class
   that the constants of one scope write the name as, and only as: for a
   path its parent's class (a core one too), for a bare name the class
   bodies around it, innermost first, then main's (a read in a method
   body, in defined?, or in a builder's block, that may run before the
   write). LR_UNKNOWN_CLASS for none, or for a scope that writes the name
   as anything else. */
static int lr_const_owner(int cls);
static int lr_class_written_as(Compiler *c, int owner, const char *name) {
  const LrHist *h = lr_hist(c->lrec, LR_KEY_CONST, lr_const_owner(owner), name, 0);
  int one = LR_UNKNOWN_CLASS;
  for (int j = 0; h && j < h->n; j++) {
    int kc = -1, k = lr_class_of(c, &h->v[j], &kc);
    if (k < 0 || kc >= 0 || (one >= 0 && one != k)) return LR_UNKNOWN_CLASS;
    one = k;
  }
  return h && h->n ? one : LR_LATER;   /* (LR_LATER: the scope writes no such name) */
}
/* The Ruby path a constant path written from a core constant spells
   (`Regexp::Syntax::Token`), in buf; 0 for a path that does not start at
   a core constant */
static int lr_core_path_text(Compiler *c, int node, char *buf, size_t cap) {
  const NodeTable *nt = c->nt;
  const char *seg[16]; int ns = 0, x = node, core = -1;
  for (; x >= 0 && nt_kind(nt, x) == NK_ConstantPathNode && ns < 16; x = nt_ref(nt, x, "parent")) seg[ns++] = lr_written_name(nt, x);
  if (x < 0 || ns == 16 || nt_kind(nt, x) != NK_ConstantReadNode) return 0;
  (void)elab_class_ref_at(c, x, &core);
  if (core < 0) return 0;
  int len = snprintf(buf, cap, "%s", lr_written_name(nt, x));
  for (int i = ns - 1; i >= 0 && len < (int)cap; i--) len += snprintf(buf + len, cap - (size_t)len, "::%s", seg[i] ? seg[i] : "");
  return len < (int)cap;
}
/* The headers by the Ruby path each spells, for lr_class_by_core_path, built
   on the first question that reaches it: a header's class keeps the Ruby
   path it resolved to when it is qualified, else its compact path's own text.
   hdr_unknown: a qualified header whose class is not registered yet, whose
   path is then not known, which makes every answer unknown. */
static void lr_names_headers(Compiler *c, ElabNames *nx) {
  const NodeTable *nt = c->nt;
  char hp[512];
  if (nx->hdr_built) return;
  nx->hdr_built = 1;
  static const NodeKind HK[] = { NK_ClassNode, NK_ModuleNode };
  for (int hk = 0; hk < 2; hk++)
    NT_FOREACH_KIND(nt, HK[hk], h) {
      int cp = nt_ref(nt, h, "constant_path");
      /* a qualified header's class keeps the Ruby path it resolved to */
      int qual = cp >= 0 && nt_str(nt, cp, "qc_name") != NULL;
      int qk = qual ? elab_header_class(c, h, NULL, NULL) : -1;
      if (qual && qk < 0) { nx->hdr_unknown = 1; continue; }   /* (not registered yet: its path is not known) */
      const char *rn = qual ? class_ruby_name(c, qk) : NULL;
      if (!rn && cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode && lr_core_path_text(c, cp, hp, sizeof hp)) rn = hp;
      if (!rn) continue;
      char *own = sp_xstrdup(rn);   /* (rn may be the buffer hp) */
      ani_add(&nx->hdr, own, qual ? qk : elab_header_class(c, h, NULL, NULL));
    }
  ani_sort(&nx->hdr);
}
void elab_names_end(ElabNames *nx) {
  for (int i = 0; i < nx->hdr.n; i++) free((char *)nx->hdr.e[i].name);
  ani_free(&nx->hdr);
  ani_free(&nx->byname);
  ani_free(&nx->byleaf);
  nx->hdr_unknown = nx->hdr_built = nx->cls_built = 0;
}
/* The last segment of a Ruby name. */
static const char *lr_ruby_leaf(const char *rn) {
  const char *l = rn;
  for (const char *q = strstr(rn, "::"); q; q = strstr(q + 2, "::")) l = q + 2;
  return l;
}
/* The program's classes by Ruby name and by the last segment of it, in
   class order within a name. Built on the first ask, as the scans it
   replaces ran from it: class_ruby_name keeps the name it first builds. */
static void lr_names_classes(Compiler *c, ElabNames *nx) {
  if (nx->cls_built) return;
  nx->cls_built = 1;
  for (int k = 0; k < c->nclasses; k++) {
    const char *rn = class_ruby_name(c, k);
    if (!rn) continue;
    ani_add(&nx->byname, rn, k);
    ani_add(&nx->byleaf, lr_ruby_leaf(rn), k);
  }
  ani_sort(&nx->byname);
  ani_sort(&nx->byleaf);
}
/* The first class of an index by name, LR_UNKNOWN_CLASS for none; *n, when
   given, the number of classes of the name. */
static int lr_class_by_name(const ANameIndex *x, const char *name, int *n) {
  int lo = ani_first(x, name), cnt = 0;
  for (int q = lo; q < x->n && sp_streq(x->e[q].name, name); q++) cnt++;
  if (n) *n = cnt;
  return cnt ? x->e[lo].v : LR_UNKNOWN_CLASS;
}
/* The classes the walk has registered, by Ruby name and by its last
   segment, for the walk's own lookups (elab_header_entity asks once per
   header, while classes are still being registered, so an index built after
   the walk cannot serve it). Each ask extends them to the classes registered
   since the last, in class order. The index answers as the scan it replaces
   because nothing renames or re-encloses a class during the walk: a class
   gets its enclosing class and its Ruby path as it is registered, and the
   qualification renames classes after the walk, so the name read for a class
   when it is first asked about is the name it keeps (a top-level class
   answers its own name, uncached, which no step of the walk changes
   either). An entry whose class no longer carries the name is skipped
   (lr_walk_class_by_name); the one case that check cannot catch is a class
   that gains a name after it was indexed, which the walk does not do: it
   registers a class under the name it keeps (a builder `X = Class.new`
   registers the class as X, as it is written). The names are the index's
   own copies. */
static void lr_walk_classes(Compiler *c) {
  LoadRecord *r = c->lrec;
  for (int k = r->cn_done; k < c->nclasses; k++) {
    const char *rn = class_ruby_name(c, k);
    if (!rn) continue;
    char *own = sp_xstrdup(rn);
    SP_VEC_ENSURE(r->cn_cls, r->cn_cap, r->cn_n + 1, 64);
    r->cn_cls[r->cn_n++] = k;
    anh_add(&r->cn_name, own);
    anh_add(&r->cn_leaf, lr_ruby_leaf(own));
  }
  r->cn_done = c->nclasses;
}
/* The first class registered whose Ruby name (leaf: the last segment of it)
   is name, LR_UNKNOWN_CLASS for none; *n, when given, how many have it. A
   class whose name has changed since it was indexed is not one. */
static int lr_walk_class_by_name(Compiler *c, int leaf, const char *name, int *n) {
  LoadRecord *r = c->lrec;
  const ANameHash *h = leaf ? &r->cn_leaf : &r->cn_name;
  int cnt = 0, first = LR_UNKNOWN_CLASS;
  lr_walk_classes(c);
  for (int i = h->nb ? h->head[sp_strhash(name) % (unsigned)h->nb] : -1; i >= 0; i = h->next[i]) {
    if (!sp_streq(h->key[i], name)) continue;
    int k = r->cn_cls[i];
    const char *rn = class_ruby_name(c, k);
    if (!rn || !sp_streq(leaf ? lr_ruby_leaf(rn) : rn, name)) continue;
    if (!cnt++ || k < first) first = k;
  }
  if (n) *n = cnt;
  return first;
}
/* The first class of the program whose Ruby name (leaf: the last segment of
   it) is name, LR_UNKNOWN_CLASS for none; *n, when given, how many have it.
   With the lookups (nx) a bisection; without them, for the walk's lookups,
   the classes registered so far (lr_walk_class_by_name). */
static int lr_find_class(Compiler *c, ElabNames *nx, int leaf, const char *name, int *n) {
  if (!nx) return lr_walk_class_by_name(c, leaf, name, n);
  lr_names_classes(c, nx);
  return lr_class_by_name(leaf ? &nx->byleaf : &nx->byname, name, n);
}
/* A path from a core constant the program does not reopen as a class
   (`Regexp::Syntax::Token`) is absolute: the class whose header spells
   that Ruby path (the headers by path, nx), else the class its parent's
   class writes the name as */
static int lr_class_written_as(Compiler *c, int owner, const char *name);
static int lr_class_by_core_path(Compiler *c, ElabNames *nx, int node, int depth) {
  const NodeTable *nt = c->nt;
  char path[512];
  if (depth > 8 || !lr_core_path_text(c, node, path, sizeof path)) return LR_UNKNOWN_CLASS;
  lr_names_headers(c, nx);
  if (nx->hdr_unknown) return LR_UNKNOWN_CLASS;
  int one = LR_UNKNOWN_CLASS;
  for (int q = ani_first(&nx->hdr, path); q < nx->hdr.n && sp_streq(nx->hdr.e[q].name, path); q++) {
    int k = nx->hdr.e[q].v;
    if (k < 0 || (one >= 0 && one != k)) return LR_UNKNOWN_CLASS;
    one = k;
  }
  if (one >= 0) return one;
  int par = nt_ref(nt, node, "parent");
  if (par < 0 || nt_kind(nt, par) != NK_ConstantPathNode) return LR_UNKNOWN_CLASS;
  int pc = lr_class_by_core_path(c, nx, par, depth + 1);
  if (pc < 0) return LR_UNKNOWN_CLASS;
  int o = lr_class_written_as(c, pc, lr_written_name(nt, node));
  return o == LR_LATER ? LR_UNKNOWN_CLASS : o;
}
static int lr_class_named(Compiler *c, ElabNames *nx, int node, int depth, int core_ok) {
  const NodeTable *nt = c->nt;
  int core = -1, ci = elab_class_ref_at(c, node, &core);
  if (ci != LR_UNKNOWN_CLASS) return ci < LR_MAIN || (core >= 0 && !core_ok) ? LR_UNKNOWN_CLASS : ci;
  NodeKind k = nt_kind(nt, node);
  const char *nm = lr_written_name(nt, node);
  if (depth > 8 || !nm) return LR_UNKNOWN_CLASS;
  if (k == NK_ConstantPathNode) {
    int par = nt_ref(nt, node, "parent");
    int pc = par < 0 ? LR_MAIN : lr_class_named(c, nx, par, depth + 1, 1);
    if (pc < LR_MAIN) return lr_class_by_core_path(c, nx, node, depth);
    int o = lr_class_written_as(c, pc, nm);
    return o == LR_LATER ? LR_UNKNOWN_CLASS : o;
  }
  /* (`class Foo < Foo`'s superclass is read around the header, before
     the class it defines exists: only where the record settles it) */
  if (k != NK_ConstantReadNode || nt_int(nt, node, "qc_outer_super", 0)) return LR_UNKNOWN_CLASS;
  const int *par = comp_parent_map(c);
  for (int a = lr_root_read(nt, node) ? -1 : par[node]; a >= 0; a = par[a]) {   /* (`::X`, read as X: Object's alone) */
    NodeKind ak = nt_kind(nt, a);
    if (ak == NK_SingletonClassNode) return LR_UNKNOWN_CLASS;
    if (!nt_is_class_or_mod_kind(ak)) continue;
    int cls = elab_header_class(c, a, NULL, NULL);
    if (cls < 0) return LR_UNKNOWN_CLASS;
    int o = lr_class_written_as(c, cls, nm);
    if (o != LR_LATER) return o;
  }
  int o = lr_class_written_as(c, LR_MAIN, nm);
  return o == LR_LATER ? LR_UNKNOWN_CLASS : o;
}
int elab_class_named(Compiler *c, ElabNames *nx, int node) {
  int ci = c->lrec ? lr_class_named(c, nx, node, 0, 0) : LR_UNKNOWN_CLASS;
  return ci >= 0 ? ci : -1;
}
/* The classes the writes a lookup collected (r->cand, answer o) make, in
   *out (the caller frees it): their count, -1 for a write that is no
   class or for a lookup that found none */
static int lr_cand_classes(Compiler *c, int o, LrClassSet *s, int **out) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (o == ELAB_NO || r->cand_bad || !r->ncand) return -1;
  for (int i = 0; i < r->ncand && !s->bad; i++) {
    const LrDef *d = r->cand[i];
    int ci = lr_class_of(c, d, NULL);
    if (ci >= LR_MAIN) lr_cls_add(s, ci);
    else if (nt_kind(nt, d->node) == NK_ConstantWriteNode) for_each_value_position(nt, nt_ref(nt, d->node, "value"), 0, lr_value_leaf, s);
    else s->bad = 1;
  }
  if (s->bad) { free(s->v); return -1; }
  *out = s->v;
  return s->n;
}
int elab_class_candidates(Compiler *c, int node, int **out) {
  LoadRecord *r = elab_fresh(c);
  const NodeTable *nt = c->nt;
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  LrClassSet s = { c, NULL, 0, 0, 0 };
  *out = NULL;
  if (e < 0 || r->st[e].frame >= 0 || nt_kind(nt, node) != NK_ConstantReadNode || lr_root_read(nt, node)) return -1;
  r->ncand = r->cand_bad = 0;
  r->collect = 1;
  int o = lr_const_at(c, node, lr_written_name(nt, node), elab_point_of(c, node), NULL, LR_KEY_CONST);
  r->collect = 0;
  return lr_cand_classes(c, o, &s, out);
}

/* The one class a constant read or path the record cannot settle names,
   asked once the record is made: every write its lookup may end in makes
   that class (a header under a run-time condition, read after the
   condition; a builder written unless defined, then reopened);
   -1 for none, for several, or for a read the frame cannot place */
static int lr_path_candidates(Compiler *c, int node, int **out) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  int par = nt_ref(nt, node, "parent"), at = lr_anchor(c, node);
  int e = at >= 0 && at < r->n ? r->at[at] : -1;
  LrClassSet s = { c, NULL, 0, 0, 0 };
  *out = NULL;
  if (e < 0 || r->st[e].frame >= 0 || par < 0) return -1;
  int pc = lr_class_ref_at(c, par, NULL);
  if (pc < LR_MAIN) return -1;
  LoadPoint p = elab_point_of(c, at);
  r->ncand = r->cand_bad = 0;
  r->collect = 1;
  int o = lr_const_in(c, pc, lr_written_name(nt, node), p, p.region < 0, pc == LR_MAIN, NULL, 0, LR_KEY_CONST);
  r->collect = 0;
  return lr_cand_classes(c, o, &s, out);
}
int elab_class_ref_one(Compiler *c, int node) {
  LoadRecord *r = lr_get(c);
  if (!r->recorded || r->walk || r->plan_depth || !elab_plan_enter(c, node)) return -1;
  int *v = NULL, n = nt_kind(c->nt, node) == NK_ConstantPathNode ? lr_path_candidates(c, node, &v) : elab_class_candidates(c, node, &v);
  elab_plan_leave(c);
  int one = n == 1 && v[0] >= 0 ? v[0] : -1;
  free(v);
  return one;
}

/* The constant reference `ref` (a path, its parents too), which the walk
   has not placed yet, stands at statement e's point: placed now, as the walk
   places it next, for a lookup that cannot wait for it */
static void lr_place_ref(LoadRecord *r, const NodeTable *nt, int ref, int e, unsigned char bits) {
  for (int x = ref; e >= 0 && x >= 0 && x < r->n && (nt_is_const_ref_kind(nt_kind(nt, x)));
       x = nt_kind(nt, x) == NK_ConstantPathNode ? nt_ref(nt, x, "parent") : -1)
    if (r->at[x] == -2) { r->at[x] = e; r->bits[x] = bits; }
}

/* The class a call's receiver names: none or self, the frame's (its
   singleton where self is a singleton class); a constant, its class (not
   singleton), read at its statement's point (a def's `def K.m` and a call's
   `K.attr_reader` receiver are not entered by the walk) */
static int lr_receiver(ElabRec *x, int recv, int fc, int fs, int *sg, unsigned char bits) {
  NodeKind k = recv >= 0 ? nt_kind(x->c->nt, recv) : NK_SelfNode;
  *sg = k == NK_SelfNode && (fs == LR_FS_SCLASS || fs == LR_FS_IEVAL_SCLASS);
  if (k == NK_SelfNode) return fc;
  if (!x->unplaced) lr_place_ref(x->r, x->c->nt, recv, x->cur, bits);
  return lr_class_ref_at(x->c, recv, NULL);
}


/* The call whose block opens the frame of a statement: the statement's
   own call, a written value's, or either side of `x rescue y`; -1 for
   none, and LR_UNKNOWN_CLASS when both sides of a rescue modifier open
   one, which the walk gives the statement's one frame */
static int lr_frame_call(const NodeTable *nt, int node) {
  NodeKind k = nt_kind(nt, node);
  int v = k == NK_CallNode || k == NK_RescueModifierNode ? node : nt_ref(nt, node, "value");
  int a = v, b = -1;
  if (v >= 0 && nt_kind(nt, v) == NK_RescueModifierNode) { a = nt_ref(nt, v, "expression"); b = nt_ref(nt, v, "rescue_expression"); }
  int fa = a >= 0 && nt_kind(nt, a) == NK_CallNode && nt_ref(nt, a, "block") >= 0 && elab_opens_frame(nt, a);
  int fb = b >= 0 && nt_kind(nt, b) == NK_CallNode && nt_ref(nt, b, "block") >= 0 && elab_opens_frame(nt, b);
  return fa && fb ? LR_UNKNOWN_CLASS : fa ? a : fb ? b : -1;
}

/* The frame entry e's body opens: its class in fc[e], singleton in fs[e];
   for any other statement, the frame it stands in. */
static void lr_frame(ElabRec *x, int e) {
  const NodeTable *nt = x->c->nt;
  const LrStmt *s = &x->r->st[e];
  int f = s->frame, node = s->node, cls = f >= 0 ? x->fc[f] : LR_MAIN, sg = f >= 0 ? x->fs[f] : 0;
  NodeKind k = nt_kind(nt, node);
  int call = lr_frame_call(nt, node);
  x->vs[e] = BVIS_PUBLIC;
  if (nt_is_class_or_mod_kind(k)) { cls = elab_header_class(x->c, node, NULL, NULL); sg = 0; }
  else if (k == NK_SingletonClassNode) {
    int ex = nt_ref(nt, node, "expression");
    if (nt_kind(nt, ex) != NK_SelfNode) lr_place_ref(x->r, nt, ex, x->cur, 0);
    cls = nt_kind(nt, ex) == NK_SelfNode ? cls : lr_class_ref_at(x->c, ex, NULL);
    sg = LR_FS_SCLASS;
  }
  else if ((k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode || k == NK_LocalVariableWriteNode) &&
           class_def_body(x->c->nt, node) >= 0) {
    /* `X = Struct.new(:a) do`, `A::B = Class.new do`: the class made at the write */
    cls = lr_builder_class(x->c, node); sg = 0;
  }
  else if (call == LR_UNKNOWN_CLASS) { cls = LR_UNKNOWN_CLASS; sg = 0; }
  else if (call >= 0) {
    const char *nm = nt_str(nt, call, "name");
    int rsg, crecv = nt_ref(nt, call, "receiver");
    /* (a receiver naming the body's own class another way than self, as a
       local that holds it: the block is the body's, #10785) */
    if (crecv >= 0 && is_class_eval_family(nm) && class_eval_on_body_self(x->c, call)) crecv = -1;
    cls = is_class_eval_family(nm) || is_instance_eval_family(nm) ? lr_receiver(x, crecv, cls, sg, &rsg, 0) : LR_UNKNOWN_CLASS;
    /* the receiver's singleton side is self's, and a class_eval's definee */
    sg = is_instance_eval_family(nm) ? (rsg ? LR_FS_IEVAL_SCLASS : LR_FS_IEVAL) : rsg ? LR_FS_SCLASS : LR_FS_NONE;
  }
  if (cls < LR_MAIN) cls = LR_UNKNOWN_CLASS;
  x->fc[e] = cls; x->fs[e] = (unsigned char)sg;
}

/* A visibility word's SP_VIS_* (module_function: private) */
static unsigned char lr_vis(int bvis) {
  return bvis == BVIS_PRIVATE || bvis == BVIS_MODULE_FUNCTION ? SP_VIS_PRIVATE : bvis == BVIS_PROTECTED ? SP_VIS_PROTECTED : SP_VIS_PUBLIC;
}

/* The method scope the scope walk made of def or define_method node
   `node`, which it tells as it makes one (elab_def_scope), ahead of the
   record's version of it; 0 for none */
void elab_def_scope(Compiler *c, int node, int scope) {
  LoadRecord *r = lr_get(c);
  if (node < 0) return;
  if (node >= r->ndscope) {
    int n = node + 1 > 2 * r->ndscope ? node + 1 : 2 * r->ndscope;
    r->dscope = sp_xrealloc(r->dscope, sizeof *r->dscope * (size_t)n);
    memset(r->dscope + r->ndscope, 0, sizeof *r->dscope * (size_t)(n - r->ndscope));
    r->ndscope = n;
  }
  r->dscope[node] = scope;
}
static int lr_def_scope(const LoadRecord *r, int node) {
  return node >= 0 && node < r->ndscope ? r->dscope[node] : 0;
}
int elab_def_scope_of(Compiler *c, int node) { return lr_def_scope(lr_get(c), node); }

/* Does module_function copy a version of this kind to the singleton: a
   def, a define_method and a `module_function :n` of a name do; an alias
   (or the forwarder of one), an attr reader or writer and an undef do not
   (CRuby makes no copy for those under the bare word either) */
static int lr_mf_copies(LrKind kind, const char *target) {
  return !target && (kind == LR_DEF || kind == LR_DEFINE_METHOD || kind == LR_VIS);
}

/* A method version of (cls, sg, name) by node, under the visibility state
   bvis: the frame's where the version is the frame's own definee's (a
   `class << self` body's def is the singleton's), public for one on
   another receiver (`def self.m` in a class body, `K.attr_reader`); a
   module_function one also copies it to the singleton */
static int lr_vis_at(Compiler *c, int cls, const char *name, int sg, LoadPoint p);

static void lr_event(ElabRec *x, int cls, int sg, const char *name, LrKind kind, int node, int vis);

/* ...: a definition of initialize and its kin is private wherever it
   stands, and an alias, or an alias's forwarder (lr_def), takes its
   original's visibility */
static int lr_chain_open(Compiler *c, int cls);
static int lr_main_alias_vis(Compiler *c, const char *target, LoadPoint p);
static int lr_original_vis(Compiler *c, int cls, const char *name, int node);
/* Is `name` on side sg an instance method CRuby makes private whatever word is around its def (initialize and its
   kin)? */
static int lr_kin_name(const char *name, int sg) { return !sg && name && is_implicitly_private_name(name); }
static int lr_body_def_version(Compiler *c, const int *par, int n, int d, int sg);
static void lr_method(ElabRec *x, int cls, int sg, const char *name, int node, LrKind kind, int bvis, int may, const char *target) {
  /* (a class ivar's accessor is the compiler's, no Ruby method: it has no history) */
  if (cls < LR_MAIN || !name || is_class_ivar_accessor_name(name)) return;
  /* an alias (or the forwarder of one) takes the visibility of the method the chain of its class finds as its
     original at the alias, a builtin's among them (`alias pp puts` is private, as Kernel#puts is), not its section's */
  int vis = lr_vis(bvis), ov = target && !sg && cls >= LR_MAIN && (kind == LR_ALIAS || kind == LR_DEF) ? lr_original_vis(x->c, cls, target, node) : -1;
  if (ov < 0 && target) ov = lr_vis_at(x->c, cls, target, sg, elab_point_of(x->c, node));
  const LrHist *th = (x->unplaced || x->nbody) && target ? lr_hist(x->r, cls, sg, target, 0) : NULL;
  for (int i = th ? th->n - 1 : -1; i >= 0; i--)   /* a body's own original, which no query at a point sees: an unplaced body's, or one a body in a value made at its statement (its entries stand at one point) */
    if (th->v[i].kind <= LR_VIS && (th->v[i].unplaced || (x->nbody && th->v[i].node < x->r->n && x->r->at[th->v[i].node] == x->cur))) { ov = th->v[i].vis; break; }
  /* (main's alias of an original its own history does not hold: Object's
     lookup's, lr_main_alias_vis) */
  if (target && ov < 0 && cls == LR_MAIN && !x->unplaced) ov = lr_main_alias_vis(x->c, target, elab_point_of(x->c, node));
  if ((kind == LR_DEF || kind == LR_DEFINE_METHOD) && lr_kin_name(name, sg)) vis = SP_VIS_PRIVATE;
  if (target && !x->unplaced) lr_settle_add(x->r, SET_ALIAS, node, cls, sg, may, vis, name);
  if (ov >= 0) vis = ov;
  /* (a body's entry is a version of it only for a def, a visibility word with names or a definer call
     (lr_body_call), of names the program makes no entry of the call plan cannot answer next to it, the entries
     the plan answers as a body's versions
     (lr_body_def_version): any other a body makes stays unplaced, as lr_body_defs records it, its answer from the
     start) */
  const int *par = x->body ? lr_par(x->c, 0) : NULL;
  int vkey = node * 2 + sg + 1, body = 0;
  if ((kind <= LR_WRITER || kind == LR_VIS) && x->body) {
    if (x->vkey != vkey) x->vkey = vkey, x->vans = (unsigned char)lr_body_def_version(x->c, par, x->r->n, node, sg);
    body = x->vans ? x->body : 0;
  }
  if (body && lr_chain_open(x->c, cls)) return;   /* (lr_body_versions) */
  int sc = kind == LR_DEF || kind == LR_DEFINE_METHOD ? lr_def_scope(x->r, node) : 0;
  lr_version(x->r, cls, sg, name, (LrDef){ node, (unsigned char)kind, (unsigned char)vis, (unsigned char)may, 0, target, .unplaced = body ? 0 : x->unplaced, .scope = sc, .body = body,
                                                       .arm1 = kind == LR_DEF ? nt_int(x->c->nt, node, "cond_first_arm", 0) : 0, .cut = x->cut });
  if (x->nbody && kind <= LR_REMOVE) lr_nbody_note(x->r, x->nbody - 1, cls, sg, name);
  lr_event(x, cls, sg, name, kind, node, vis);
  if (!sg && bvis == BVIS_MODULE_FUNCTION && lr_mf_copies(kind, target)) {
    /* (a body's copy is a version of the singleton's as the word's is of the instance side's: its scope the def
       live at the word, lr_body_copy_scope) */
    lr_version(x->r, cls, 1, name, (LrDef){ node, LR_COPY, SP_VIS_PUBLIC, (unsigned char)may, 0, name, .unplaced = body ? 0 : x->unplaced, .scope = sc, .body = body });
    if (x->nbody) lr_nbody_note(x->r, x->nbody - 1, cls, 1, name);
    lr_event(x, cls, 1, name, LR_COPY, node, SP_VIS_PUBLIC);
  }
}

/* The class a frame's def, alias or undef defines on (in *sg, on its
   singleton) */
static int lr_definee(int fc, int fs, int *sg) {
  *sg = fs != LR_FS_NONE;
  return fs == LR_FS_IEVAL_SCLASS ? LR_UNKNOWN_CLASS : fc;
}

/* A def's version. The forwarder desugar_inherited_aliases makes of an
   alias of an inherited method (`def nw(*a, &b) = nw#inherited(*a, &b)`)
   is that alias: it takes the visibility of the method it names, not its
   section's, so it names it as an alias does. */
/* A receiver-less def in a `K.instance_eval { }` frame defines on K's
   singleton: kept by def node for the scope pass, which placed the def's
   scope before the record saw the def (elab_def_definee reads it) */
static void lr_def_definee_set(LoadRecord *r, int def, int cls, int sg) {
  if (def < 0) return;
  if (def >= r->nddef) {
    int n = def + 1 > 2 * r->nddef ? def + 1 : 2 * r->nddef;
    r->ddef = sp_xrealloc(r->ddef, sizeof *r->ddef * (size_t)n);
    memset(r->ddef + r->nddef, 0, sizeof *r->ddef * (size_t)(n - r->nddef));
    r->nddef = n;
  }
  r->ddef[def] = ((cls + 2) << 1) | (sg ? 1 : 0);
}
int elab_def_definee(Compiler *c, int node, int *sg) {
  LoadRecord *r = lr_get(c);
  if (node < 0 || node >= r->nddef || !r->ddef[node]) { if (sg) *sg = 0; return -1; }
  if (sg) *sg = r->ddef[node] & 1;
  return (r->ddef[node] >> 1) - 2;
}
static void lr_def(ElabRec *x, int def, int fc, int fs, int bvis, int may) {
  const NodeTable *nt = x->c->nt;
  int recv = nt_ref(nt, def, "receiver"), sg, cls = lr_definee(fc, fs, &sg);
  if (recv >= 0) { cls = lr_receiver(x, nt_def_receiver(nt, recv), fc, LR_FS_SCLASS, &sg, LR_LATE | LR_BODY); sg = 1; bvis = BVIS_PUBLIC; }
  else if (fs == LR_FS_IEVAL && cls >= 0) lr_def_definee_set(x->r, def, cls, sg);
  int body = nt_int(nt, def, "alias_forwarder", 0) ? nt_ref(nt, def, "body") : -1, n = 0;
  const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  const char *fwd = n == 1 && nt_kind(nt, st[0]) == NK_CallNode ? nt_str(nt, st[0], "name") : NULL;
  /* a forwarder to a builtin's method (desugar_inherited_aliases' over a Hash
     subclass's `[]=`): no program def of the name gives it a visibility, and
     the builtin's, which the alias kept (lr_method asks it, lr_original_vis), is public where
     the record cannot say */
  if (fwd && nt_pass_flag(nt, st[0], NT_PF_BUILTIN_ONLY)) bvis = BVIS_PUBLIC;
  lr_method(x, cls, sg, nt_str(nt, def, "name"), def, LR_DEF, bvis, may, fwd);
}

/* A write of a variable: a global's or main's instance variable's by name,
   a constant's by name and the class whose body (lexical scope) writes it,
   as lr_const_owner numbers it (0: not known) */
static int lr_const_owner(int cls) { return cls >= LR_MAIN ? cls + 2 : 0; }
static int lr_sg_const_owner(int cls) { return cls >= LR_MAIN ? -cls - 2 : 0; }

/* Is p a path of constant names alone (`A::B`, `::A`, `A`)? */
static int lr_const_chain(const NodeTable *nt, int p) {
  for (; p >= 0; p = nt_ref(nt, p, "parent"))
    if (!nt_is_const_ref_kind(nt_kind(nt, p))) return 0;
  return 1;
}

/* The owner of the constant the write node sets through the path `path`
   (`path::X = v`, `path.const_set(:X, v)`): the class the reference names
   where it stands. Object, written `Object` or through an alias of it, is
   main's (LR_MAIN), where `::X` and a top-level write go, whether the
   program reopens it before, after or not at all (a record made again
   after the walk gives the walk's owner). The walk visits a path after a
   value that opens a statement of its own (a block run at once); a path of
   names it has not reached is placed with its write, whose statement it
   runs in. */
static int lr_path_const_owner(Compiler *c, int node, int path) {
  LoadRecord *r = c->lrec;
  if (node < r->n && r->at[node] >= 0 && lr_const_chain(c->nt, path))
    for (int p = path; p >= 0 && p < r->n && r->at[p] == -2; p = nt_ref(c->nt, p, "parent")) {
      r->at[p] = r->at[node];
      r->bits[p] = r->bits[node];
    }
  int core, cls = lr_class_ref_at(c, path, &core);
  return lr_const_owner(core == CORE_OBJECT ? LR_MAIN : cls);
}

/* A known class's singleton has its own constant history, disjoint from
   the class's. A singleton of an arbitrary object remains unknown. */
static int lr_singleton_class(Compiler *c, int f) {
  int ex = nt_ref(c->nt, c->lrec->st[f].node, "expression");
  return nt_kind(c->nt, ex) == NK_SelfNode ? lr_cref(c, f) : lr_class_ref_at(c, ex, NULL);
}
static int lr_singleton_owner(Compiler *c, int f) {
  return lr_sg_const_owner(lr_singleton_class(c, f));
}

/* A constant of a reopened Object is a top-level one: CRuby's Object is
   main's constant table, where a read at the top level looks, as for
   `Object::X = v` (lr_path_const_owner) */
static int lr_object_as_main(Compiler *c, int cls) {
  return cls >= 0 && cls == comp_core_class(c, CORE_OBJECT) ? LR_MAIN : cls;
}

static int lr_const_scope_owner(Compiler *c, int e) {
  const LoadRecord *r = c->lrec;
  for (int f = e >= 0 ? r->st[e].frame : -1; f >= 0; f = r->st[f].frame) {
    NodeKind k = nt_kind(c->nt, r->st[f].node);
    if (k == NK_SingletonClassNode) return lr_singleton_owner(c, f);
    if (nt_is_class_or_mod_kind(k)) break;
  }
  return lr_const_owner(lr_object_as_main(c, lr_cref(c, e)));
}
/* Is a written value nil: none, a nil, or the nil a chain of writes ends
   in (`$a = @b = nil`)? */
static int lr_nil_value(const NodeTable *nt, int v) {
  return v < 0 || nt_kind(nt, v) == NK_NilNode || comp_nil_chain_bottom(nt, v) >= 0;
}
/* Record a write under owner, numbered as lr_const_owner numbers it; the
   version keeps the class it names (LrDef.owner) */
static void lr_write(LoadRecord *r, ElabVar kind, int owner, const char *name, int node, int nilv, int may) {
  if (node >= 0 && node < r->n && (r->bits[node] & LR_LATE)) {
    const LrHist *h = lr_hist(r, -2 - (int)kind, owner, name, 0);
    for (int i = 0; h && i < h->n; i++) if (h->v[i].node == node) return;
  }
  lr_version(r, -2 - (int)kind, owner, name, (LrDef){ node, LR_WRITE, 0, (unsigned char)may, (unsigned char)nilv, NULL, owner < 0 ? -owner - 2 : owner - 2 });
}

/* Every constant assignment joins its owner's history at its point. A
   multiple assignment's targets share its completion point; a conditional
   assignment may leave the previous value in place. */
static void lr_const_write(Compiler *c, int node, int e, int fc, int fs, int may) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  int owner = lr_const_scope_owner(c, e), target = -1, v = nt_ref(nt, node, "value");
  const char *name;
  if (node < c->lrec->n && (c->lrec->bits[node] & LR_LATE)) {
    const int *par = comp_parent_map(c);
    owner = lr_const_owner(LR_MAIN);
    int in_def = 0;   /* (inside a method a `class << self` defines, self is the class) */
    for (int a = par[node]; a >= 0; a = par[a]) {
      NodeKind ak = nt_kind(nt, a);
      if (ak == NK_DefNode && nt_ref(nt, a, "receiver") < 0) in_def = 1;
      if (ak == NK_SingletonClassNode) {
        int f = a < c->lrec->n ? c->lrec->at[a] : -1;
        owner = f >= 0 && c->lrec->st[f].node == a ?
          (in_def ? lr_const_owner(lr_object_as_main(c, lr_singleton_class(c, f))) : lr_singleton_owner(c, f)) : 0;
        break;
      }
      if (nt_is_class_or_mod_kind(ak)) { owner = lr_const_owner(lr_object_as_main(c, elab_header_class(c, a, NULL, NULL))); break; }
    }
    fc = owner < 0 ? -owner - 2 : owner - 2;
    fs = owner < 0 ? LR_FS_SCLASS : LR_FS_NONE;
  }
  switch (k) {
    case NK_ConstantWriteNode: case NK_ConstantTargetNode:
    case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantOperatorWriteNode:
      break;
    case NK_ConstantPathTargetNode: target = node; break;
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode:
    case NK_ConstantPathAndWriteNode: case NK_ConstantPathOperatorWriteNode:
      target = nt_ref(nt, node, "target");
      break;
    case NK_CallNode: {
      const char *nm = nt_str(nt, node, "name");
      int a = nt_ref(nt, node, "arguments"), an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      /* a native binding's class declaration names it at Object, as its
         class table holds it (register_ffi_decls) */
      if ((name = lr_native_struct_name(nt, node))) {
        lr_write(c->lrec, ELAB_CONST, lr_const_owner(LR_MAIN), name, node, 0, may);
        return;
      }
      if (!nm || !is_const_set_name(nm) || an < 2 || !(name = vis_arg_name(nt, av[0]))) return;
      int rv = nt_ref(nt, node, "receiver");
      owner = rv < 0 || nt_kind(nt, rv) == NK_SelfNode ?
        (fs == LR_FS_SCLASS ? lr_sg_const_owner(fc) : lr_const_owner(lr_object_as_main(c, fc))) : lr_path_const_owner(c, node, rv);
      lr_write(c->lrec, ELAB_CONST, owner, name, node, lr_nil_value(nt, av[1]), may);
      return;
    }
    default: return;
  }
  if (!(name = lr_const_written(nt, node))) return;
  if (target >= 0) {
    int par = nt_ref(nt, target, "parent");
    owner = par < 0 ? lr_const_owner(LR_MAIN) : nt_kind(nt, par) == NK_SelfNode ?
      (fs == LR_FS_SCLASS ? lr_sg_const_owner(fc) : lr_const_owner(lr_object_as_main(c, fc))) : lr_path_const_owner(c, node, par);
  }
  may |= k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode ||
         k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode;
  lr_write(c->lrec, ELAB_CONST, owner, name, node, v >= 0 && lr_nil_value(nt, v), may);
}

static void lr_form_runs(ElabRec *x, int node, int cls, int sg, int may);

static int lr_name_cmp(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}
static void lr_name(LoadRecord *r, const char *name, const char *suffix) {
  if (!name) { r->names_any = 1; return; }
  r->names = lr_grow(r->names, &r->cnames, r->nnames, sizeof *r->names);
  size_t len = strlen(name) + strlen(suffix) + 1;
  char *d = sp_xmalloc(len);
  snprintf(d, len, "%s%s", name, suffix);
  r->names[r->nnames++] = d;
}

enum { LR_AUTO_FORM = 1, LR_AUTO_HELD = 2, LR_AUTO_COMPUTED = 4 };
enum { LR_AUTO_SHADOWED = -1, LR_AUTO_OBJECT = -2, LR_AUTO_UNKNOWN = -3 };

static void lr_auto_form(Compiler *c, int node, const char *name) {
  LoadRecord *r = c->lrec;
  if (!c->nautoloads || (name && !is_autoload_name(name))) return;
  if (!r->auto_forms) {
    r->nauto_forms = c->nt->count;
    r->auto_forms = sp_xcalloc((size_t)r->nauto_forms, 1);
  }
  r->auto_forms[node] |= LR_AUTO_FORM;
}

/* Does send call n, whose sends take the first `used` of its ac arguments
   av for the names, make no method of a name the record cannot read? It
   passes the method it runs at most one plain argument: no block, and no
   splat, keywords or `...` among its arguments.
   - With none: each form that names a method (define_method, attr_*,
     alias_method, remove_method, undef_method, ...) takes the name as an
     argument, and an attr form handed none makes nothing.
   - With one: in Ruby it may be `attr_reader(x)`, `include(x)`,
     `remove_method(x)`, `private(x)` or `class_eval(x)`, but no arm of
     Spinel's computed send (desugar_dynamic_send) reaches a builtin form
     that names or mixes in methods or evaluates code: on a class, main or
     any object the dispatch raises NoMethodError for such a name. Its
     arms are the program's own methods and builtins that make none
     (`const_get`, `instance_variable_get`); `method(x)` answers a Method,
     whose run is its `call`'s answer. If the dispatch ever takes such a
     form as an arm, this no longer holds.
   What the method it runs may do is the call's own answer (lr_node_defines:
   a call of a name it cannot read may define). */
static int lr_send_names_nothing(const NodeTable *nt, int n, const int *av, int ac, int used) {
  if (ac < used || ac > used + 1 || nt_ref(nt, n, "block") >= 0) return 0;
  for (int i = 0; i < ac; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_SplatNode || k == NK_KeywordHashNode || k == NK_ForwardingArgumentsNode || k == NK_BlockArgumentNode) return 0;
  }
  return 1;
}
/* Record the name lr_name just took as made at `node`, in sites v, n:
   an attr form's reader or writer (accs), an alias (als) */
static void lr_site(LoadRecord *r, LrSite **v, int *n, int node) {
  LrSite *d = sp_xrealloc(*v, sizeof **v * (size_t)(*n + 1));
  (*v = d)[(*n)++] = (LrSite){ r->names[r->nnames - 1], node };
}
/* The old name of alias node n (`alias new old`, `alias_method :new,
   :old`) when the source spells it, else NULL */
static const char *lr_alias_old(const NodeTable *nt, int n) {
  if (nt_kind(nt, n) == NK_AliasMethodNode) {
    int on = nt_ref(nt, n, "old_name");
    return on >= 0 ? vis_arg_name(nt, on) : NULL;
  }
  int ac; const int *av = nt_call_args(nt, n, &ac);
  return ac == 2 && nt_ref(nt, n, "block") < 0 ? vis_arg_name(nt, av[1]) : NULL;
}
/* The names the program defines methods by, wherever it does (a statement
   of the load phase, a class the record does not know, a method body or a
   block run later): a def's, an alias's, an attr form's, a define_method's
   or alias_method's. A definition whose name the record cannot read (a
   computed one, a send of a definition form, an eval of a String) makes it
   answer for any name. Taken once, as the record is made: the passes after
   it rename methods (alias_capture_earlier_def) and add none of the
   program's own, only the helpers they synthesize (elab_names_add). */
static void lr_names_take(Compiler *c) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  NT_FOREACH_KIND(nt, NK_DefNode, n) {
    const char *nm = nt_str(nt, n, "name");
    lr_name(r, nm, "");
    if (c->nautoloads) lr_auto_form(c, n, nm);
    if (!nm) continue;
    LrSite *d = sp_xrealloc(r->defs, sizeof *r->defs * (size_t)(r->ndefs + 1));
    (r->defs = d)[r->ndefs++] = (LrSite){ nm, n };
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, n) {
    int nn = nt_ref(nt, n, "new_name");
    const char *nm = nn >= 0 ? vis_arg_name(nt, nn) : NULL;
    lr_name(r, nm, "");
    if (nm && lr_alias_old(nt, n)) lr_site(r, &r->als, &r->nals, n);
    if (c->nautoloads) lr_auto_form(c, n, nm);
  }
  if (c->nautoloads) NT_FOREACH_KIND(nt, NK_UndefNode, n) {
    int nn = 0;
    const int *names = nt_arr(nt, n, "names", &nn);
    for (int j = 0; j < nn; j++) lr_auto_form(c, n, vis_arg_name(nt, names[j]));
  }
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    const char *nm = nt_str(nt, n, "name");
    int an = nt_ref(nt, n, "arguments"), ac = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
    if (!nm || !ac) continue;
    if (is_send_family(nm) || (is_code_eval_name(nm) && nt_ref(nt, n, "block") < 0)) {
      int sent_args = 0;
      const char *fn = call_sent_name(nt, n, &sent_args);
      if (is_code_eval_name(nm) || (!fn && !lr_send_names_nothing(nt, n, av, ac, sent_args)) || (fn && is_method_naming_call(fn)))
        r->names_any = 1;
      if (c->nautoloads && fn) {
        if (is_code_eval_name(fn)) lr_auto_form(c, n, NULL);
        else if (visibility_of_name(fn) || class_method_vis_of_name(fn))
          for (int i = sent_args; i < ac; i++) lr_auto_form(c, n, vis_arg_name(nt, av[i]));
      }
    }
    else if (is_attr_decl_reader(nm) || is_attr_decl_writer(nm))
      for (int i = 0; i < ac; i++) {
        const char *a = vis_arg_name(nt, av[i]);
        if (is_attr_decl_reader(nm)) {
          lr_name(r, a, "");
          if (a) lr_site(r, &r->accs, &r->naccs, n);
          lr_auto_form(c, n, a);
        }
        if (is_attr_decl_writer(nm)) {
          lr_name(r, a, "=");
          if (a) lr_site(r, &r->accs, &r->naccs, n);
        }
      }
    else if (is_define_method_name(nm) || is_define_singleton_method_name(nm) || is_alias_method_name(nm)) {
      const char *dn = vis_arg_name(nt, av[0]);
      lr_auto_form(c, n, dn);
      /* (a define_method of a computed name with its body as a block
         literal defines a method that runs that block, of some name:
         lr_anon_defines answers what a call of it may do) */
      int blk = nt_ref(nt, n, "block");
      if (!dn && !is_alias_method_name(nm) && ac == 1 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
        r->anon_blocks = lr_grow(r->anon_blocks, &r->canon, r->nanon, sizeof *r->anon_blocks);
        r->anon_blocks[r->nanon++] = blk;
        continue;
      }
      lr_name(r, dn, "");
      if (dn && is_alias_method_name(nm) && lr_alias_old(nt, n)) lr_site(r, &r->als, &r->nals, n);
    }
    else if (c->nautoloads && (is_undef_method_name(nm) || is_remove_method_name(nm) ||
                             visibility_of_name(nm) || class_method_vis_of_name(nm)))
      for (int i = 0; i < ac; i++) {
        NodeKind k = nt_kind(nt, av[i]);
        if (k == NK_ArrayNode && (visibility_of_name(nm) || class_method_vis_of_name(nm))) {
          int ne = 0;
          const int *ev = nt_arr(nt, av[i], "elements", &ne);
          for (int j = 0; j < ne; j++) lr_auto_form(c, n, vis_arg_name(nt, ev[j]));
        }
        else if (k != NK_DefNode) lr_auto_form(c, n, vis_arg_name(nt, av[i]));
      }
  }
  if (r->nnames > 1) qsort(r->names, (size_t)r->nnames, sizeof *r->names, lr_name_cmp);
  if (r->ndefs > 1) qsort(r->defs, (size_t)r->ndefs, sizeof *r->defs, lr_name_cmp);   /* the name leads an LrSite */
  if (r->naccs > 1) qsort(r->accs, (size_t)r->naccs, sizeof *r->accs, lr_name_cmp);
  if (r->nals > 1) qsort(r->als, (size_t)r->nals, sizeof *r->als, lr_name_cmp);
}

/* The entries of `name` in v, n of size sz sorted by the name that leads
   each (lr_name_cmp): the first, and their number in *k */
static const void *lr_name_range(const void *v, int n, size_t sz, const char *name, int *k) {
  const char *m = n ? bsearch(&name, v, (size_t)n, sz, lr_name_cmp) : NULL, *lo = m, *hi = m, *end = (const char *)v + (size_t)n * sz;
  *k = 0;
  if (!m) return NULL;
  while (lo > (const char *)v && lr_name_cmp(lo - sz, &name) == 0) lo -= sz;
  while (hi + sz < end && lr_name_cmp(hi + sz, &name) == 0) hi += sz;
  *k = (int)((size_t)(hi - lo) / sz) + 1;
  return lo;
}

int elab_mix_on_singleton(int kind) { return kind == LR_EXTEND || kind == LR_SG_PREPEND; }

/* The kind of mixin call node (named nm) in a frame that is a singleton class's
   (sg) or not. A singleton's include is an extend, and its prepend goes in
   front of its own methods; so does the `extend` that
   desugar_singleton_class_mixin makes of one (singleton_class.prepend M,
   class << K; prepend M), whichever frame it now stands in. */
static LrMixKind lr_mix_kind(const NodeTable *nt, int node, const char *nm, int sg) {
  int marked = (int)nt_pass_flag(nt, node, NT_PF_SCLASS_PREPEND), pre = is_prepend_name(nm) || marked;
  if (sg || marked) return pre ? LR_SG_PREPEND : LR_EXTEND;
  return is_include_name(nm) ? LR_INCLUDE : pre ? LR_PREPEND : LR_EXTEND;
}

/* Is node `sup` the constant Object (a superclass, a header's name)? */
static int elab_names_object(const NodeTable *nt, int sup) {
  return nt_kind(nt, sup) == NK_ConstantReadNode && nt_str(nt, sup, "name") && is_object_class_name(nt_str(nt, sup, "name"));
}
/* Does the header at node n open a class inside another's body, or under a
   path (`class A::B`)? It is then A's B, not the builtin its leaf names.
   Object's body is the top level's: `class Object; module Process` reopens
   the builtin, as CRuby's Object holds the top-level constants. */
static int lr_header_nested(const NodeTable *nt, const int *par, int n) {
  int cp = nt_ref(nt, n, "constant_path");
  if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode) {
    /* (`class ::B` names the top level's B wherever it stands) */
    if (nt_ref(nt, cp, "parent") < 0) return 0;
    return 1;
  }
  for (int p = par[n]; p >= 0; p = par[p]) {
    if (nt_kind(nt, p) == NK_ClassNode && elab_names_object(nt, nt_ref(nt, p, "constant_path"))) continue;
    if (nt_is_class_or_mod_kind(nt_kind(nt, p))) return 1;
  }
  return 0;
}
/* The builtin classes and modules a header of the program reopens, by the
   name the header makes its class under (lr_reopened), taken before the
   walk: a reference to one before its header waits for the class
   (LR_LATER). So does a Thread or a Fiber an attr declaration names: the
   walk makes its reopening there (handle_attr_form). */
static void lr_reopens_take(Compiler *c) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const int *par = comp_parent_map(c);
  for (int pass = 0; pass < 3; pass++)
    NT_FOREACH_KIND(nt, pass == 2 ? NK_CallNode : pass ? NK_ModuleNode : NK_ClassNode, n) {
      const char *nm = pass < 2 ? class_def_key(c, n) : handle_attr_decl(nt, n);
      if (!nm || !(is_builtin_class_name(nm) || is_builtin_module_const_name(nm))) continue;
      if (pass < 2 && lr_header_nested(nt, par, n)) continue;
      r->reopens = lr_grow(r->reopens, &r->creopens, r->nreopens, sizeof *r->reopens);
      r->reopens[r->nreopens++] = sp_xstrdup(nm);
    }
  if (r->nreopens > 1) qsort(r->reopens, (size_t)r->nreopens, sizeof *r->reopens, lr_name_cmp);
}
/* The names the source's reflection readers name, taken before the walk,
   ahead of the passes that rewrite readers (desugar_defined_method_call,
   desugar_respond_to_probe): respond_to?, method_defined? and their kin and
   a Method's makers (is_method_presence_query 1) by a literal name, called
   by their own names or through the send family, a send of a send too
   (whose first argument, when no literal, may name any of them), a call under defined?, and the queries a fold has answered already (def_asked,
   desugar_engine_branches). They answer from the final method tables, so a call
   they guard runs where they say the method is there (lr_late_make). A
   list of methods or a name the record cannot read may be any (refl_any).
   A respond_to? the version cells may answer (respond_to_cells_shape), and
   a defined? of a call on a constant or self, which becomes one, go to
   refl_cell instead, and a method list on a constant (list_cells_shape)
   to refl_cell_list (its cells, of every method of its side it may list:
   a class-side list names no instance method, nor an instance-method list
   a class method; an instance's body versions it lists are late, as for
   the instance's presence readers), and a Method's maker of that shape
   (capture_cells_shape) to refl_capt: of a class's own class method, they
   read the cells of the entry its call takes (cplan_cmethod_presence), or
   take the entry. Every other reader but a Method's maker answers from
   the table (refl_table, elab_method_reflected), kept by the sides whose
   methods it may report (sides: 1 the instance side, 2 the class side);
   but a respond_to?, defined? or method_defined? of an instance's method,
   which the plan's presence answers (cplan_presence), to refl_fixed too
   (pres: its class side alone); and a respond_to? called by its name, on
   any value, to neither for the class side, whose class method a class
   value's arm answers by its cells (pres 3: cplan_class_value_presence). */
enum { LR_REFL_TABLE, LR_REFL_MAKER, LR_REFL_CELL, LR_REFL_CAPT };
static void lr_refl_list(LoadRecord *r, char ***l, int *n, int *cap, const char *name) {
  *l = lr_grow(*l, cap, *n, sizeof **l);
  (*l)[(*n)++] = sp_xstrdup(name);
}
static void lr_refl_add(LoadRecord *r, const char *name, int kind, int sides, int pres) {
  if (!name) { r->refl_any = 1; return; }
  if (kind == LR_REFL_CELL) { lr_refl_list(r, &r->refl_cell, &r->nrefl_cell, &r->crefl_cell, name); return; }
  if (kind == LR_REFL_CAPT) { lr_refl_list(r, &r->refl_capt, &r->nrefl_capt, &r->crefl_capt, name); return; }
  if (kind == LR_REFL_MAKER) lr_refl_list(r, &r->refl_maker, &r->nrefl_maker, &r->crefl_maker, name);
  lr_refl_list(r, &r->refl, &r->nrefl, &r->crefl, name);
  if (kind != LR_REFL_TABLE) return;
  for (int sg = 0; sg < 2; sg++) {
    if (!(sides & (1 << sg)) || (sg && (pres & 2))) continue;
    lr_refl_list(r, &r->refl_table[sg], &r->nrefl_table[sg], &r->crefl_table[sg], name);
    if (sg || !pres) lr_refl_list(r, &r->refl_fixed[sg], &r->nrefl_fixed[sg], &r->crefl_fixed[sg], name);
  }
}
/* The sides whose methods table reader call n, asking rn, may report:
   method_defined? and its kin a receiver's instance methods (1), but a
   singleton class's class methods (2); any other reader an instance's on
   `X.new` (1), and either on any other receiver (3) */
static int lr_refl_sides(const NodeTable *nt, int n, const char *rn) {
  int recv = nt_ref(nt, n, "receiver");
  const char *rcn = recv >= 0 && nt_kind(nt, recv) == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
  if (is_method_defined_query(rn)) return is_singleton_class_name(rcn) ? 2 : 1;
  return is_new_name(rcn) ? 1 : 3;
}
static void lr_refl_take(Compiler *c) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    int ac = 0, a = 0, pq;
    const int *av = call_args(nt, n, &ac);
    const char *rn = call_sent_name(nt, n, &a);
    /* (a send whose name only the run knows is the arms desugar_dynamic_send makes of it: real calls, which ask the plan) */
    if (!rn) continue;
    int ls = list_cells_shape(nt, n);
    if (ls && sp_streq(rn, nt_str(nt, n, "name"))) {   /* (reads the cells of every method of its side; one of the other side it does not name) */
      r->refl_cell_list |= (unsigned char)ls;
      continue;
    }
    if (list_chain_shape(nt, n) && sp_streq(rn, nt_str(nt, n, "name"))) {   /* (a chain's list reads the cells of a body's versions, the tables for the rest) */
      r->refl_cell_list |= 4;
      continue;
    }
    if ((pq = is_method_presence_query(rn)))
      lr_refl_add(r, pq == 1 && a < ac ? vis_arg_name(nt, av[a]) : NULL,
                  respond_to_cells_shape(nt, n) ? LR_REFL_CELL : capture_cells_shape(nt, n) ? LR_REFL_CAPT :
                  is_method_object_maker(rn) ? LR_REFL_MAKER : LR_REFL_TABLE, lr_refl_sides(nt, n, rn),
                  !is_method_presence_name_query(rn) ? 0 : is_respond_to_name(nt_str(nt, n, "name")) ? 3 : 1);
  }
  NT_FOREACH_KIND(nt, NK_DefinedNode, n) {
    int v = nt_ref(nt, n, "value"), rv = v >= 0 ? nt_ref(nt, v, "receiver") : -1;
    NodeKind rk = rv >= 0 ? nt_kind(nt, rv) : NK_SelfNode;
    /* (another receiver's, a respond_to? called by its name there too: pres 3) */
    if (v >= 0 && nt_kind(nt, v) == NK_CallNode)
      lr_refl_add(r, nt_str(nt, v, "name"),
                  rk == NK_SelfNode || rk == NK_ConstantReadNode || rk == NK_ConstantPathNode ? LR_REFL_CELL : LR_REFL_TABLE, 3, 3);
  }
  for (int i = 0; i < c->ndef_asked; i++) lr_refl_add(r, c->def_asked[i], LR_REFL_TABLE, 3, 0);
  if (r->nrefl > 1) qsort(r->refl, (size_t)r->nrefl, sizeof *r->refl, lr_name_cmp);
  for (int sg = 0; sg < 2; sg++) {
    if (r->nrefl_table[sg] > 1) qsort(r->refl_table[sg], (size_t)r->nrefl_table[sg], sizeof *r->refl_table[sg], lr_name_cmp);
    if (r->nrefl_fixed[sg] > 1) qsort(r->refl_fixed[sg], (size_t)r->nrefl_fixed[sg], sizeof *r->refl_fixed[sg], lr_name_cmp);
  }
  if (r->nrefl_cell > 1) qsort(r->refl_cell, (size_t)r->nrefl_cell, sizeof *r->refl_cell, lr_name_cmp);
  if (r->nrefl_capt > 1) qsort(r->refl_capt, (size_t)r->nrefl_capt, sizeof *r->refl_capt, lr_name_cmp);
  if (r->nrefl_maker > 1) qsort(r->refl_maker, (size_t)r->nrefl_maker, sizeof *r->refl_maker, lr_name_cmp);
}

/* What code the record cannot follow may do, kept in its opaque entry's
   vis, and what a method body may do when it runs (lr_body_defines): 0
   nothing; LR_OPAQUE_WRITES, only write a variable (an instance variable,
   a global, a class variable), as an attr's method (LR_READER, LR_WRITER)
   or a def whose body does no more; LR_OPAQUE_DEFINES, anything (a send,
   an eval, a mixin a pass made, a program method that may define, one the
   record cannot pin). Only the defining ones may supply a method
   (lr_unordered_supply). */
enum { LR_OPAQUE_WRITES = 1, LR_OPAQUE_DEFINES };
/* (lr_body_defines' direct for the answer that reads the tree alone: lr_node_defines) */
enum { LR_DEFINES_TREE = 2 };

static int lr_body_defines(Compiler *c, int def, int direct, int depth);
static int lr_callbacks_define(Compiler *c, int depth);

static int lr_body_def(const NodeTable *nt, const int *par, int n, int node);
static int lr_const_seen(Compiler *c, const char *name);
static int lr_super(Compiler *c, int cls);
static int lr_chain_bound(Compiler *c);

/* Is constant `name` bound once, so that what it names never changes: the
   record sees every write of it (lr_const_seen), the source writes it with
   class and module headers alone, which reopen what the first made, or
   with one write and no header, and no remove_const may take it away? */
static const struct LrFinal *lr_final_of(Compiler *c, const char *name);
static int lr_const_final(Compiler *c, const char *name) {
  if (!lr_const_seen(c, name)) return 0;
  const struct LrFinal *f = lr_final_of(c, name);
  int writes = f ? f->writes : 0, headers = f ? f->headers : 0;
  return !(writes > 1 || (writes && headers)) && !c->lrec->fin_calls && !(f && f->removed);
}

/* ...asked of a constant's name (a read of it) once the record is made */
int elab_const_name_final(Compiler *c, const char *name) {
  return c->lrec && name && lr_const_final(c, name);
}

/* ...asked of a write of it after the walk (an_const_presence) */
int elab_const_write_final(Compiler *c, int write) {
  const char *nm = c->lrec ? lr_const_written(c->nt, write) : NULL;
  return nm && lr_const_final(c, nm);
}

/* The innermost body around node, as the extents count bodies (LrExt): a
   def's, a lambda's, an END's, the block of a call; -1 for none */
static int lr_body_around(const NodeTable *nt, const int *par, int n, int node) {
  for (int p = node >= 0 && node < n ? par[node] : -1; p >= 0 && p < n; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_LambdaNode || k == NK_PostExecutionNode ||
        (k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p)) return p;
  }
  return -1;
}

/* The class constant k names, read where statement e stands (a body's
   receiver the walk does not enter: placed as the climb places it, as a
   placed def's receiver is, lr_receiver), when the constant is bound once
   (lr_const_final, where fin is set): a body's definer may run long after the
   load phase, and a later write would change what it names. A def's own
   receiver is asked without it for the version it makes (lr_body_target,
   not walk), as it was before: the version is ordered against the calls by
   its extent, which for a body no call reaches is never, and the def is no
   held one (lr_body_holds asks with it). LR_UNKNOWN_CLASS for any other */
static int lr_body_const(Compiler *c, int k, int e, int fin) {
  const NodeTable *nt = c->nt;
  if (k < 0 || e < 0 || nt_kind(nt, k) != NK_ConstantReadNode || (fin && !lr_const_final(c, lr_written_name(nt, k)))) return LR_UNKNOWN_CLASS;
  lr_place_ref(c->lrec, nt, k, e, LR_LATE | LR_BODY);
  int cls = lr_class_ref_at(c, k, NULL);
  return cls >= LR_MAIN ? cls : LR_UNKNOWN_CLASS;
}

static int lr_body_self(Compiler *c, const int *par, int n, int node, int e);
static void lr_bform_miss(LoadRecord *r, int header);
static int lr_bform_pending(const LoadRecord *r);
/* Where a definer at node with no point defines, as CRuby's cref and self
   take it where it runs, climbing the tree from it to the file's top level:
   a class or module body's class, a `class << x` body's singleton
   (LR_FS_SCLASS), a class_eval block's receiver, an instance_eval block's
   receiver's singleton (LR_FS_IEVAL), main's at the top level (LR_MAIN);
   a method's, a lambda's or a block's body keeps the scope it is written in.
   With self, the class object self is there instead (LR_UNKNOWN_CLASS for
   no class: main, an object): a class body's class, an eval block's
   receiver, in a method body the class whose singleton method the method
   is, and in a `class << x` body x's singleton, as x's class with
   LR_FS_SCLASS; in a define_singleton_method's block its receiver, which
   the method it defines runs on, and in a define_method's block an
   object (LR_UNKNOWN_CLASS, LR_FS_OBJECT). LR_UNKNOWN_CLASS where the
   record cannot tell (a receiver it does not resolve, e statement the
   receivers are read at; e < 0 reads none, so only the frames the tree
   spells resolve). *at, where asked for (NULL: not), is the node of the
   frame an object's self was taken from: the block or the def. */
static int lr_body_frame(Compiler *c, const int *par, int n, int node, int e, int self, int *fs, int *at) {
  const NodeTable *nt = c->nt;
  *fs = LR_FS_NONE;
  if (at) *at = -1;
  for (int v = node, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
    NodeKind k = nt_kind(nt, p);
    if ((nt_is_class_or_mod_kind(k)) && nt_ref(nt, p, "body") == v) {
      int cls = elab_header_class(c, p, NULL, NULL);
      if (cls == LR_UNKNOWN_CLASS) lr_bform_miss(c->lrec, p);
      return cls;
    }
    if (k == NK_SingletonClassNode && nt_ref(nt, p, "body") == v) {
      int ex = nt_ref(nt, p, "expression");
      *fs = LR_FS_SCLASS;
      return nt_kind(nt, ex) == NK_SelfNode ? lr_body_self(c, par, n, p, e) : lr_body_const(c, ex, e, 1);
    }
    if (self && k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p && is_define_method_name(nt_str(nt, par[p], "name"))) {
      *fs = LR_FS_OBJECT;
      if (at) *at = p;
      return LR_UNKNOWN_CLASS;
    }
    if (k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p && elab_opens_frame(nt, par[p])) {
      const char *nm = nt_str(nt, par[p], "name");
      int rv = nt_ref(nt, par[p], "receiver");
      if (self && is_instance_eval_family(nm) && rv >= 0 && nt_kind(nt, rv) != NK_ConstantReadNode && nt_kind(nt, rv) != NK_ConstantPathNode &&
          nt_kind(nt, rv) != NK_SelfNode) {
        *fs = LR_FS_OBJECT;
        if (at) *at = p;
        return LR_UNKNOWN_CLASS;
      }
      if (!is_class_eval_family(nm) && !is_instance_eval_family(nm)) return LR_UNKNOWN_CLASS;   /* (a class builder's block: lr_body_defs) */
      int cls = rv < 0 || nt_kind(nt, rv) == NK_SelfNode ? lr_body_self(c, par, n, par[p], e) : lr_body_const(c, rv, e, 1);
      if (!self && is_instance_eval_family(nm)) *fs = LR_FS_IEVAL;
      return cls;
    }
    /* (a constant's class_eval block whose value is read, spliced in place, desugar_class_eval_value: self there is
       that class, which the tree no longer names) */
    if (k == NK_ParenthesesNode && nt_int(nt, p, "self_rebound", 0)) return LR_UNKNOWN_CLASS;
    if (self && k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p) {
      const char *nm = nt_str(nt, par[p], "name");
      int rv = nt_ref(nt, par[p], "receiver");
      if (is_define_singleton_method_name(nm))
        return rv < 0 || nt_kind(nt, rv) == NK_SelfNode ? lr_body_self(c, par, n, par[p], e) : lr_body_const(c, rv, e, 1);
    }
    if (k == NK_DefNode && self) {   /* self in a method's body: the class whose singleton method it is */
      int rv = nt_ref(nt, p, "receiver"), rk = rv >= 0 ? nt_def_receiver(nt, rv) : -1, xfs;
      if (rk >= 0) return nt_kind(nt, rk) == NK_SelfNode ? lr_body_self(c, par, n, p, e) : lr_body_const(c, rk, e, 1);
      int pend = lr_bform_pending(c->lrec), cls = lr_body_frame(c, par, n, p, e, 0, &xfs, NULL);
      if (xfs != LR_FS_SCLASS && xfs != LR_FS_IEVAL) {
        *fs = LR_FS_OBJECT;
        if (at) *at = p;
        lr_bform_miss(c->lrec, pend);   /* (the answer is an object, not the class the walk read) */
      }
      return xfs == LR_FS_SCLASS || xfs == LR_FS_IEVAL ? cls : LR_UNKNOWN_CLASS;
    }
  }
  return self ? LR_UNKNOWN_CLASS : LR_MAIN;
}
/* ...the class object self is at node, as lr_body_frame takes it with self;
   LR_UNKNOWN_CLASS for a singleton class (self in a `class << x` body),
   whose singleton the record holds no history of */
static int lr_body_self(Compiler *c, const int *par, int n, int node, int e) {
  int fs, pend = lr_bform_pending(c->lrec), cls = lr_body_frame(c, par, n, node, e, 1, &fs, NULL);
  if (fs != LR_FS_NONE) lr_bform_miss(c->lrec, pend);   /* (a singleton class: not the class the walk read) */
  return fs == LR_FS_NONE ? cls : LR_UNKNOWN_CLASS;
}

/* A visibility word a method body runs on the methods it names
   (`private :m`, `protected :a, :b`, `public [:c]`, `private def m`), or
   on the class methods it names (`private_class_method :m`,
   `public_class_method def self.m`), itself or sent (`send(:private,
   :m)`, vis_word_call): one with no receiver but self and at least one
   argument, each a literal name or a def (with no receiver
   for an instance word, on self for a class-method word), or one array of
   names. Its visibility (BVIS_*), else 0; a bare word there changes
   nothing. module_function makes the method private and copies it to the
   module's singleton (lr_method, lr_body_copy_scope), as far as its names
   reach (lr_word_reach). */
static int lr_body_word(const NodeTable *nt, int node) {
  int skip = 0;
  const char *wn = vis_word_call(nt, node, &skip);
  int cside = class_method_vis_of_name(wn) != 0, bvis = cside ? class_method_vis_of_name(wn) : visibility_of_name(wn);
  int rv = bvis ? nt_ref(nt, node, "receiver") : -1, an = bvis ? nt_ref(nt, node, "arguments") : -1, ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (av) av += skip, ac -= skip;
  if (ac <= 0 || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) return 0;
  for (int i = 0; i < ac; i++) {
    int en = 1;
    const int *ev = nt_kind(nt, av[i]) == NK_ArrayNode ? nt_arr(nt, av[i], "elements", &en) : &av[i];
    /* (an instance word's `def self.m` makes a class method, whose name the word looks up among the instance
       methods: NameError; a class-method word's `def m` the other way round, and one on another object) */
    if (nt_kind(nt, av[i]) == NK_DefNode) {
      int dr = nt_ref(nt, av[i], "receiver");
      if (cside ? dr < 0 || nt_kind(nt, dr) != NK_SelfNode : dr >= 0) return 0;
    }
    /* (an Array only as the one argument: CRuby raises TypeError at a mixed word, `private :m, [:n]`, past the
       names ahead of the Array) */
    if (nt_kind(nt, av[i]) == NK_ArrayNode && ac > 1) return 0;
    for (int k = 0; k < en; k++)
      if (!vis_arg_name(nt, ev[k]) && (ev != &av[i] || nt_kind(nt, av[i]) != NK_DefNode)) return 0;
  }
  return bvis;
}
/* ...how far visibility word node reaches on class cls's side sg (lr_word_side): how many of its names, in order, it
   applies before the first that raises, the only ones the record makes its versions of (lr_word_reach), which it
   counts as applied though the word's statement is partial where the word runs (lr_word_runs). The record limits
   every visibility word so, as CRuby's runs it (rb_mod_modfunc, set_method_visibility): a name no method of the class
   has where the word runs raises NameError, and the names ahead of it have changed. For module_function
   LR_MF_INERT where its self is no module (a class, or a singleton class, a `class << self` body's in a module too,
   has no module_function: NoMethodError, and nothing changes), and in *copies whether it also copies the names to
   the singleton: only where it makes every name private and is given no Array, which its copy loop then raises
   TypeError for (emit_vis_word_absent). Every name (INT_MAX, *copies 1) for a word with an argument that is no
   literal name (it evaluates first, and a raise there changes none) or not known to run */
enum { LR_MF_INERT = -1 };
/* ...is word a visibility word, which the record makes its versions of the names it reaches (lr_word_reach)? */
static int lr_word_reach_limits(const NodeTable *nt, int node) {
  const char *w = vis_word_call(nt, node, NULL);
  return visibility_of_name(w) != 0 || class_method_vis_of_name(w) != 0;
}
/* ...is it module_function? */
static int lr_word_is_mf(const NodeTable *nt, int node) {
  return visibility_of_name(vis_word_call(nt, node, NULL)) == BVIS_MODULE_FUNCTION;
}
/* ...does class or module j, or a module its record's includes or prepends hold, have an entry of instance method nm
   the record holds (a def, an alias, an attribute, a define_method), or a builtin module among them nm as a builtin
   method (elab_module_has_method)? The record's mixins, which hold the includes the walk has run, as the classes'
   tables do only once it ends. The lookup starts at j's origin, as CRuby's does: j's own prepends (depth 0) are
   ahead of it, an included module's are not */
static int lr_mixin_class(Compiler *c, LrMixin *m);
static int lr_mod_has(Compiler *c, int j, const char *nm, int depth);
/* Is module mod surely an ancestor of class cls as the record holds them where the walk is: one of cls's
   includes or prepends that surely ran (not a conditional one, `include M if flag`), of a module they mix in, or a
   superclass's? (`include M unless include?(M)`, lowered to the include with the mark guarded_include, runs
   nothing and fires no hook where it is; where the ancestry is unsure the include stands.) */
static int lr_mixes_in(Compiler *c, int cls, int mod, int depth) {
  if (cls < 0 || cls >= c->nclasses || mod < 0 || depth > lr_chain_bound(c)) return 0;
  LrClass *k = lr_class(c->lrec, cls);
  for (int i = 0; k && i < k->nmix; i++) {
    LrMixin *m = &k->mix[i];
    if ((m->kind != LR_INCLUDE && m->kind != LR_PREPEND) || m->cond || !m->applied) continue;
    int mm = lr_mixin_class(c, m);
    if (mm == mod) return 1;
    if (mm >= 0 && mm != cls && lr_mixes_in(c, mm, mod, depth + 1)) return 1;
  }
  return k && k->has_sup && k->sup >= 0 && k->sup != cls && lr_mixes_in(c, k->sup, mod, depth + 1);
}
/* ...does the module mixin m mixes in, other than j, have it: a program module's chain, or a builtin module the
   program does not reopen by its builtin id (lr_mixin_class) */
static int lr_mixin_has(Compiler *c, LrMixin *m, int j, const char *nm, int depth) {
  int mod = lr_mixin_class(c, m);
  return mod < 0 ? mod < LR_BUILTIN && builtin_id_has_instance_method(mod, nm) : mod != j && lr_mod_has(c, mod, nm, depth);
}
static int lr_mod_has(Compiler *c, int j, const char *nm, int depth) {
  if (j < 0 || j >= c->nclasses || depth > lr_chain_bound(c)) return 0;
  const LrHist *h = lr_hist(c->lrec, j, 0, nm, 0);
  for (int v = 0; h && v < h->n; v++) if (h->v[v].kind <= LR_COPY) return 1;
  int bid = c->classes[j].is_builtin_const ? builtin_mixin_module_id(c->classes[j].name) : 0;
  if (bid && builtin_id_has_instance_method(bid, nm)) return 1;
  LrClass *k = lr_class(c->lrec, j);
  for (int i = 0; k && i < k->nmix; i++) {
    LrMixin *m = &k->mix[i];
    if ((m->kind == LR_INCLUDE || (m->kind == LR_PREPEND && depth > 0)) && lr_mixin_has(c, m, j, nm, depth + 1)) return 1;
  }
  return 0;
}
/* See analyze.h. */
int elab_module_has_method(Compiler *c, int mod, const char *nm) {
  if (!c->lrec || !nm || mod < 0 || mod >= c->nclasses) return 0;
  /* (the module's chain from its origin, then Object's from Object itself, its prepends too, depth 1: its
     reopening's and main's top-level includes, and Kernel's reopening) */
  if (lr_mod_has(c, mod, nm, 0) || lr_mod_has(c, lr_core(c->lrec, CORE_OBJECT), nm, 1) ||
      lr_mod_has(c, lr_core(c->lrec, CORE_KERNEL), nm, 1))
    return 1;
  const LrHist *h = lr_hist(c->lrec, LR_MAIN, 0, nm, 0);   /* (a top-level def is Object's private method) */
  for (int v = 0; h && v < h->n; v++) if (h->v[v].kind <= LR_COPY) return 1;
  LrClass *km = lr_class(c->lrec, LR_MAIN);
  for (int i = 0; km && i < km->nmix; i++) {
    if (km->mix[i].kind == LR_INCLUDE && lr_mixin_has(c, &km->mix[i], LR_MAIN, nm, 0)) return 1;
  }
  return builtin_id_has_instance_method(class_builtin_parent(c, mod), nm);
}
/* ...does the node run whenever the program does, each node on the way up to the main file's top level one of a
   straight-line form: a statement list, a class or module body or a `class << x` body, a `begin` with no rescue or
   ensure clause, and a def a visibility word takes (`private def m`)? Not a block, a condition, a loop, parentheses under
   a rescue modifier or a rescued begin, where an earlier statement's raise, or none, decides. */
static int lr_path_sure(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const int *par = lr_par(c, 1);
  for (int a = node, k = 0; a >= 0 && par && k < 4096; a = par[a], k++) {
    NodeKind kind = nt_kind(nt, a);
    if (kind == NK_ProgramNode) return a == nt_root(nt, 0);
    if (kind == NK_BeginNode && (nt_ref(nt, a, "rescue_clause") >= 0 || nt_ref(nt, a, "ensure_clause") >= 0)) return 0;
    if (kind == NK_CallNode && a != node) {
      if (!vis_word_call(nt, a, NULL)) return 0;   /* (the call a def is the argument of) */
      continue;
    }
    if (kind != NK_StatementsNode && kind != NK_ClassNode && kind != NK_ModuleNode && kind != NK_SingletonClassNode &&
        kind != NK_BeginNode && kind != NK_ArgumentsNode && kind != NK_DefNode && kind != NK_CallNode && kind != NK_AliasMethodNode)
      return 0;
    if (kind == NK_DefNode && a != node) return 0;
  }
  return 0;
}
/* ...does the class's own history hold a def, define_method or attr_* of the name, on a straight-line path, ahead of p, with
   no undef or removal: the method the lookup finds from the class's origin, where a module the class itself prepends
   stands in front of it (lr_link_sure) and answers the search first? */
static int lr_class_def_sure(Compiler *c, int cls, int sg, const char *nm, LoadPoint p) {
  const LrHist *h = lr_hist(c->lrec, cls, sg, nm, 0);
  int found = 0;
  for (int i = 0; h && i < h->n; i++) {
    const LrDef *v = &h->v[i];
    if (v->kind == LR_UNDEF || v->kind == LR_REMOVE) return 0;
    if ((v->kind == LR_DEF || v->kind == LR_DEFINE_METHOD || v->kind == LR_READER || v->kind == LR_WRITER) && !v->may && !v->unplaced &&
        !v->body && !v->absent && v->node >= 0 && v->node < c->node_cap && c->node_cbody[v->node] == cls &&
        elab_cmp(elab_point_of(c, v->node), p) == PROG_BEFORE && lr_path_sure(c, v->node))
      found = 1;
  }
  return found;
}
/* A search of the modules' mixins starts (lr_may_mix, lr_cut_mix_has): each module's are searched once in it, as a
   module many paths reach (`include A, B`, both of which include C) answers the same on each, no match where the
   search goes on */
static void lr_mix_walk_start(LoadRecord *r) {
  if (r->mixwalk_n < r->ncls + 1) {
    free(r->mixwalk);
    r->mixwalk = sp_xcalloc((size_t)r->ncls + 1, sizeof *r->mixwalk);
    r->mixwalk_n = r->ncls + 1;
  }
  if (!++r->mixmark) {
    memset(r->mixwalk, 0, sizeof *r->mixwalk * (size_t)r->mixwalk_n);
    r->mixmark = 1;
  }
}
/* ...has the search walked module mod's mixins already? Marks them where not */
static int lr_mix_walked(LoadRecord *r, int mod) {
  if (mod + 1 < 0 || mod + 1 >= r->mixwalk_n) return 0;
  if (r->mixwalk[mod + 1] == r->mixmark) return 1;
  r->mixwalk[mod + 1] = r->mixmark;
  return 0;
}
/* ...does mixin m of class or module j bring nm through an include or prepend, its own or one in its module's chain,
   that the record holds as one that may not run where its statement does (LrMixin.may)? */
static int lr_cut_mix_has(Compiler *c, LrMixin *m, int j, const char *nm, int depth) {
  if (m->kind != LR_INCLUDE && m->kind != LR_PREPEND) return 0;
  if (m->may && depth > 0 && lr_mixin_has(c, m, j, nm, 1)) return 1;
  int mod = lr_mixin_class(c, m);
  LrClass *km = mod >= 0 && mod != j && depth < lr_chain_bound(c) && !lr_mix_walked(c->lrec, mod) ? lr_class(c->lrec, mod) : NULL;
  for (int i = 0; km && i < km->nmix; i++)
    if (lr_cut_mix_has(c, &km->mix[i], mod, nm, depth + 1)) return 1;
  return 0;
}
/* ...an include or prepend m (of class j's), or one its module's mixins bring, that may not run where its body does
   (in_body: one the body itself may not run, behind a condition or a part of its statement that may raise first:
   LrMixin.cond, LrMixin.may), and brings nm (NULL: any name) */
static int lr_may_mix(Compiler *c, LrMixin *m, int j, const char *nm, int in_body, int depth) {
  if (m->kind != LR_INCLUDE && m->kind != LR_PREPEND) return 0;
  int may = in_body ? m->cond || m->may : elab_mixin_may_not_run(m) || elab_mixin_may(c, m);
  if (may && (!nm || lr_mixin_has(c, m, j, nm, 1))) return 1;
  int mod = lr_mixin_class(c, m);
  LrClass *km = mod >= 0 && mod != j && depth < lr_chain_bound(c) && !lr_mix_walked(c->lrec, mod) ? lr_class(c->lrec, mod) : NULL;
  for (int i = 0; km && i < km->nmix; i++)
    if (lr_may_mix(c, &km->mix[i], mod, nm, in_body, depth + 1)) return 1;
  return 0;
}
/* See analyze.h. */
int elab_body_may_mixes(Compiler *c, int mod) {
  if (!c->lrec || !c->lrec->recorded || mod < 0) return 0;
  for (int a = 0; a < c->nclasses; a++) {
    LrClass *kc = lr_class(c->lrec, a);
    for (int i = 0; kc && i < kc->nmix; i++)
      if ((kc->mix[i].kind == LR_INCLUDE || kc->mix[i].kind == LR_PREPEND) && (kc->mix[i].cond || kc->mix[i].may) &&
          lr_mixin_class(c, &kc->mix[i]) == mod) return 1;
  }
  return 0;
}
/* See analyze.h. */
int elab_chain_may_mixin(Compiler *c, int cls, const char *nm, int in_body) {
  if (!c->lrec || !c->lrec->recorded) return 0;
  lr_mix_walk_start(c->lrec);
  for (int a = cls, d = 0; a >= 0 && a < c->nclasses && d < lr_chain_bound(c); a = lr_super(c, a), d++) {
    LrClass *kc = lr_class(c->lrec, a);
    for (int i = 0; kc && i < kc->nmix; i++)
      if (lr_may_mix(c, &kc->mix[i], a, nm, in_body, 0)) return 1;
  }
  return 0;
}
/* See analyze.h. */
int elab_chain_cut_mixin_has(Compiler *c, int node, int cls, const char *nm) {
  if (!c->lrec || !c->lrec->recorded || !nm) return 0;
  lr_mix_walk_start(c->lrec);
  LoadPoint p = elab_point_of(c, node);
  for (int a = cls, d = 0; a >= 0 && a < c->nclasses && d < lr_chain_bound(c); a = lr_super(c, a), d++) {
    LrClass *kc = lr_class(c->lrec, a);
    /* (the class's prepends, then its own table, which a sure def ends the search at, then its includes) */
    for (int i = 0; kc && i < kc->nmix; i++)
      if (kc->mix[i].kind == LR_PREPEND && lr_cut_mix_has(c, &kc->mix[i], a, nm, 0)) return 1;
    if (lr_class_def_sure(c, a, 0, nm, p)) return 0;
    for (int i = 0; kc && i < kc->nmix; i++)
      if (kc->mix[i].kind == LR_INCLUDE && lr_cut_mix_has(c, &kc->mix[i], a, nm, 0)) return 1;
  }
  return 0;
}
/* ...does class or module cls have Object on its chain, as the record holds it (so Object's entries and the top level's
   are among its methods): a module always, a class whose chain is proven to end at Object, none that ends at BasicObject,
   at a superclass constant the record does not resolve to a builtin (a shadowing program constant, an alias, any
   expression), or where the record does not hold it? */
static int lr_object_chain(Compiler *c, int cls) {
  if (cls >= 0 && cls < c->nclasses && comp_class_is_module(c, &c->classes[cls])) return 1;   /* (a module's word looks into Object too) */
  /* (the record's chain ends at LR_MAIN for a class whose parent is the default: its last class says by its header what
     the default stands for, as the header's constant resolves in its lexical scope: lr_class_ref_at) */
  for (int a = cls, prev = -1, k = 0; k < lr_chain_bound(c); prev = a, a = lr_super(c, a), k++) {
    if (a == LR_MAIN) {
      LrClass *kc = prev >= 0 ? lr_class(c->lrec, prev) : NULL;
      if (!kc) return 0;
      if (!kc->has_sup) return 1;   /* (no superclass written) */
      int core = -1;
      lr_class_ref_at(c, kc->sup_ref, &core);
      return core >= 0 && core != CORE_BASIC_OBJECT;   /* (a builtin it resolves to: all but BasicObject descend from Object) */
    }
    if (a < 0 || a >= c->nclasses || a == lr_core(c->lrec, CORE_BASIC_OBJECT)) return 0;
    if (a == lr_core(c->lrec, CORE_OBJECT)) return 1;
  }
  return 0;
}
/* ...does class cls reach the one that holds a sure entry (owner) through links that surely ran: its superclass header
   and each include or prepend of a module, themselves on a straight-line path, transitively, none through a module the
   class itself prepends? Object's entries and the top level's are the class's where Object is on its chain
   (lr_object_chain). */
static int lr_link_sure(Compiler *c, int cls, int owner, int sg, int depth) {
  if (owner < 0 || owner == lr_core(c->lrec, CORE_OBJECT)) return depth ? 0 : lr_object_chain(c, cls);
  if (owner == cls) return 1;
  if (cls < 0 || cls >= c->nclasses || depth > 8) return 0;
  int sup = lr_super(c, cls);
  if (sup >= 0 && c->classes[cls].def_node >= 0 && lr_path_sure(c, c->classes[cls].def_node) && lr_link_sure(c, sup, owner, sg, depth + 1))
    return 1;
  const LrClass *kc = sg ? NULL : lr_class(c->lrec, cls);
  for (int i = 0; kc && i < kc->nmix; i++) {
    LrMixin *m = &kc->mix[i];
    /* (the lookup starts at the class's origin: a module the class itself prepends is ahead of it, not found) */
    if (m->kind == LR_EXTEND || ((m->kind == LR_PREPEND || m->kind == LR_SG_PREPEND) && !depth) || m->cond || m->node < 0 || !lr_path_sure(c, m->node))
      continue;
    int mod = lr_mixin_class(c, m);
    if (mod >= 0 && lr_link_sure(c, mod, owner, sg, depth + 1)) return 1;
  }
  return 0;
}
/* ...does class or module cls (side sg) surely have a method named nm where word node runs (at p)? Sure is a proven
   form only: an entry the program's record finds there (lr_search: a def, alias, attribute or include that comes after
   the word is no method yet) that is a def, a define_method or attr_* with a literal name, or an alias whose original is
   itself sure at the alias, on a straight-line path from the main file's top level (lr_path_sure) and reached through
   links that are too (lr_link_sure); or, where no entry of the program's own answers the name (a def after the word, an
   undef or a removal does), a builtin method. Anything else, a def in a block, a condition, a loop, a rescue modifier
   or a rescued begin, a Struct's or Data's member, an unplaced or a method body's entry, a chain the record does not
   hold to its end, is unknown, and so is no: the reach stops there and the names from there on keep the answer they
   have without the word. The record knows nothing of the methods a native binding or a builtin class's reopening gives,
   so a word's reach is asked only where it is observable (lr_word_reach) */
static int lr_has_at(Compiler *c, int cls, int sg, const char *nm, LoadPoint p, int depth);
static int lr_chain_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap);
static int lr_in_ancestry(Compiler *c, int cls, int sg, int k, LoadPoint p);
/* ...what one entry d a method's body makes says of the name at point p: 1 where its body surely ran ahead of p, -1 where it first
   runs after p or never (or d takes the name away and runs after p: it changes nothing there), 0 where it may have run before p or
   the extent is not known, 2 for an entry no body makes */
static int lr_runs_with_body(const NodeTable *nt, const int *par, int n, int d, int body);
static int lr_chain_whole(Compiler *c, int cls, int sg, const char *nm, LoadPoint p);
static int lr_runs_ready(const Compiler *c, const LoadRecord *r) {
  int want = r->plan_depth ? 1 : r->builds;
  return r->rend && r->runs_of == want && r->runs_ncls == c->nclasses && r->runs_hgen == r->hgen;
}
static int lr_body_one(Compiler *c, const LrDef *d, int cls, int sg, const char *nm, LoadPoint p) {
  LoadRecord *r = c->lrec;
  if (!d->body || d->kind > LR_REMOVE) return 2;
  int ready = lr_runs_ready(c, r) && !r->ext_building && p.region == 0;
  const LrExt *e = ready && d->body < r->cextix && r->extix[d->body] ? &r->ext[r->extix[d->body] - 1] : NULL;
  int sure = e ? e->sure : LR_NEVER;
  /* (a def in a block that runs at once where its call does, `K.class_eval { def b }` in a method's body, runs whenever that
     method's body does: the method's extent orders it) */
  if (e && e->sure == LR_NEVER && e->body == LR_B_BLOCK && !d->may && elab_blocks_run_at_once(c, d->node)) {
    const int *par = lr_par(c, 1);
    int m = d->body;
    while (par && m >= 0 && m < r->n && nt_kind(c->nt, m) != NK_DefNode) m = par[m];
    const LrExt *me = par && m >= 0 && m < r->cextix && r->extix[m] ? &r->ext[r->extix[m] - 1] : NULL;
    /* (only where the block's call runs whenever the method's body does: a condition, a loop, an iterator's block, a rescue or an
       early exit ahead of it leaves the def possibly never made, lr_runs_with_body); where the chain is one the record cannot follow
       (lr_chain_whole) there is no cell to tell, and the method's extent stands as it did */
    if (me && (lr_runs_with_body(c->nt, par, r->n, par[d->body], m) || !lr_chain_whole(c, cls, sg, nm, p))) sure = me->sure;
  }
  int s = !e || e->from == 0 ? 0 : e->from == LR_NEVER ? -1 : e->from > p.seq ? -1 : !d->may && sure != LR_NEVER && sure < p.seq ? 1 : 0;
  /* (an undef or a remove a body makes takes the name away where it ran: where it may have run ahead of the word, whether the
     name stands is unknown; where it runs after, it changes nothing here) */
  return d->kind >= LR_UNDEF ? (s == -1 ? 2 : 0) : s;
}
/* ...does a method of the name stand on class cls (side sg) at point p by a version a method's body makes of it (a def, a
   define_method, an accessor, which the record holds with no point), along the ancestry the lookup uses (lr_chain_versions: a
   superclass's or an included module's body makes a name of class cls as much as its own does)? Its body's extent says (lr_body_one):
   1 where the body surely ran ahead of p, -1 where it first runs after p or never, 0 where it may have run before p or the
   extent is not known; 2 where the chain holds none. A version a module gives that cls reaches only through its own prepend
   is not one the word finds (the lookup starts at cls's origin, lr_link_sure): it counts as unknown. *other says the chain
   holds an entry no body makes (a def, an alias, an undef: lr_has_state asks it too). Asked once the run points are
   ready only: while the walk records no body's version is recorded yet */
enum { LR_BODY_VERSIONS = 32 };   /* (the versions of one name asked at once: a name with more is unknown) */
static int lr_body_state(Compiler *c, int cls, int sg, const char *nm, LoadPoint p, int *other) {
  ElabVersion ev[LR_BODY_VERSIONS];
  if (other) *other = 0;
  if (!c->lrec->recorded) return 2;
  int n = lr_chain_versions(c, cls, sg, nm, ev, LR_BODY_VERSIONS), state = 2, skipped = 0;
  if (n < 0 || n > LR_BODY_VERSIONS) return 0;
  for (int i = 0; i < n; i++) {
    int k = c->lrec->hist[ev[i].hist].a;
    if (k != cls && !lr_in_ancestry(c, cls, sg, k, p)) {   /* (a module included after the word is no link its lookup has: its version is none the word finds) */
      skipped = 1;
      continue;
    }
    int s = lr_body_one(c, ev[i].v, cls, sg, nm, p);
    if (s == 2) {
      if (other && ev[i].v->kind <= LR_REMOVE && !ev[i].v->body) *other = 1;
      continue;
    }
    if (s == 1 && k != cls && !lr_link_sure(c, cls, k, sg, 0)) s = 0;
    state = state == 2 ? s : s > state ? s : state;
  }
  return state == 2 && skipped ? -1 : state;   /* (only versions the word's lookup does not reach: the name is absent there) */
}
/* ...does the record hold cls's chain to its end, with no Struct or Data member on it (their entries are no one the record places)? */
static int lr_chain_closed(Compiler *c, int cls) {
  if (lr_chain_open(c, cls)) return 0;
  for (int a = cls, k = 0; a >= 0 && a < c->nclasses && k < lr_chain_bound(c); a = lr_super(c, a), k++)
    if (c->classes[a].is_struct || c->classes[a].is_data) return 0;
  return 1;
}
/* ...and does no code it cannot follow run that may define nm there from the word on (elab_chain_settled)? Only then do the
   versions of the name have cells the run's order settles; otherwise a def a method's body makes counts as its extent says */
static int lr_chain_whole(Compiler *c, int cls, int sg, const char *nm, LoadPoint p) {
  return lr_chain_closed(c, cls) && elab_chain_settled(c, cls, sg, nm, p);
}
/* ...do the versions of nm that a word's lookup on cls finds all stand in a chain the record holds whole (lr_chain_whole, with no
   removal or entry no point places among them), so that each has a version cell the run's order settles? Such a name is present
   or absent where the word runs by the run's cells (LR_HAS_CELL) */
static int lr_cells_settle(Compiler *c, int cls, int sg, const char *nm, LoadPoint p) {
  ElabVersion ev[LR_BODY_VERSIONS];
  int n = lr_chain_versions(c, cls, sg, nm, ev, LR_BODY_VERSIONS);
  if (n <= 0 || n > LR_BODY_VERSIONS || !lr_chain_whole(c, cls, sg, nm, p)) return 0;
  for (int i = 0; i < n; i++)
    if (ev[i].v->kind == LR_REMOVE || ev[i].v->unplaced || ev[i].v->absent) return 0;
  return 1;
}
/* ...whether nm is a method of cls (side sg) where a word runs at p: 1 surely, -1 surely not, 0 not known, LR_HAS_CELL where the
   versions a method's body makes of it may or may not have run and each has the version cell that tells (lr_cells_settle) */
static int lr_has_state(Compiler *c, int cls, int sg, const char *nm, LoadPoint p, int depth) {
  const LrDef *d = NULL;
  int o = lr_search(c, cls, sg, nm, -1, p, p.region < 0, 0, &d, 0);
  if (o == ELAB_YES) {
    if (d && d->body) {   /* (a method body's version, ordered by its body's extent) */
      int other = 0, bs = lr_body_state(c, cls, sg, nm, p, &other);
      return bs == 1 ? 1 : bs == 0 && !other && lr_cells_settle(c, cls, sg, nm, p) ? LR_HAS_CELL : 0;
    }
    /* (sure only for a proven form: a def, a define_method or attr_* with a literal name, or an alias of one that is itself
       sure at the alias; on a straight-line path from the main file's top level, reached through links that are too) */
    if (!d || d->may || d->unplaced || d->body || d->absent || d->node < 0 || d->node >= c->node_cap ||
        !(d->kind == LR_DEF || d->kind == LR_DEFINE_METHOD || d->kind == LR_READER || d->kind == LR_WRITER || d->kind == LR_ALIAS) ||
        nt_int(c->nt, d->node, "cond_dispatch", 0) || nt_int(c->nt, d->node, "cond_lone_disp", 0) || !lr_path_sure(c, d->node))
      return 0;
    int owner = c->node_cbody[d->node];
    if (!lr_link_sure(c, cls, owner, sg, 0)) return lr_class_def_sure(c, cls, sg, nm, p);
    if (d->kind == LR_ALIAS)   /* (the method it names, as the alias found it) */
      return d->target && depth < 4 && lr_has_at(c, owner >= 0 ? owner : cls, sg, d->target, elab_point_of(c, d->node), depth + 1);
    return 1;
  }
  /* (a method body's version of the name, ordered by its body's extent once the run points are ready: lr_body_state; the
     record answers a name it holds such a version of as unknown, the body's order being what it cannot tell) */
  int nonbody = 0, bs = lr_body_state(c, cls, sg, nm, p, &nonbody);   /* (nonbody: the chain's, as bs is) */
  if (bs == 1 && !nonbody) return 1;
  if (bs == 0 && !nonbody && lr_cells_settle(c, cls, sg, nm, p)) return LR_HAS_CELL;
  if (bs == 0 || (bs != 2 && nonbody)) return 0;
  /* (not known to have it: the record cannot say a conditional entry or an include ran, a chain it does not hold to its
     end, a Struct's or Data's member, an entry no point places or a method body's, which run when they run; the reach
     stops there and the names from there on keep the answer they have without the word) */
  if ((o != ELAB_NO && bs != -1) || !lr_chain_closed(c, cls)) return 0;
  if (nonbody) return 0;   /* (a def after the word, an undef, a removal, one no point places: the program's own entries answer the name) */
  if (sg ? cplan_class_builtin_has(c, cls, nm) : builtin_id_has_instance_method(class_builtin_parent(c, cls), nm)) return 1;
  /* (missing for sure where no method of the name is made anywhere, a method body's definer or another class's among them,
     or where every body's version of it first runs after the word) */
  return bs == -1 || !lr_named(c, nm) ? -1 : 0;
}
static int lr_has_at(Compiler *c, int cls, int sg, const char *nm, LoadPoint p, int depth) {
  return lr_has_state(c, cls, sg, nm, p, depth) == 1;
}
/* ...the operands of visibility word node: av[*skip .. *ac), after a sent word's own (`K.send(:private, :m)`), and in *arr whether an Array
   given alone stands for its elements (`private [:a, :b]`) */
static const int *lr_word_operands(const NodeTable *nt, int node, int *skip, int *ac, int *arr) {
  *skip = 0; *ac = 0;
  (void)vis_word_call(nt, node, skip);
  int an = nt_ref(nt, node, "arguments");
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", ac) : NULL;
  *arr = *ac - *skip == 1 && nt_kind(nt, av[*skip]) == NK_ArrayNode;
  return av;
}
/* ...how many elements word node's arguments have, as elab_word_elem counts them */
int elab_word_elems(const NodeTable *nt, int node) {
  int skip, ac, arr, n = 0;
  const int *av = lr_word_operands(nt, node, &skip, &ac, &arr);
  for (int i = skip; i < ac; i++) {
    int en = 1;
    if (arr) nt_arr(nt, av[i], "elements", &en);
    n += en;
  }
  return n;
}
/* ...does a def among the arguments of word node make the method nm (the word's arguments run before the word does:
   `private(:m, def m; end)` names a method it has)? */
static int lr_word_defines(const NodeTable *nt, int node, const char *nm, int cside) {
  int skip, ac, arr;
  const int *av = lr_word_operands(nt, node, &skip, &ac, &arr);
  for (int i = skip; i < ac; i++) {
    if (nt_kind(nt, av[i]) != NK_DefNode || !sp_streq(nt_str(nt, av[i], "name"), nm)) continue;
    int dr = nt_ref(nt, av[i], "receiver");
    if (cside ? dr >= 0 && nt_kind(nt, dr) == NK_SelfNode : dr < 0) return 1;
  }
  return 0;
}
/* ...the name of the k-th element of word node's arguments, counted as lr_word_reach counts them (an Array given alone has
   its elements in their place, a def is one element, a def's name its name): NULL for none, or for an argument that is
   no name. *def says it is a def */
const char *elab_word_elem(const NodeTable *nt, int node, int k, int *def) {
  int skip, ac, arr;
  const int *av = lr_word_operands(nt, node, &skip, &ac, &arr);
  if (def) *def = 0;
  for (int i = skip; i < ac; i++) {
    int en = 1;
    const int *ev = arr ? nt_arr(nt, av[i], "elements", &en) : &av[i];
    if (k >= en) { k -= en; continue; }
    if (nt_kind(nt, ev[k]) == NK_DefNode) { if (def) *def = 1; return nt_str(nt, ev[k], "name"); }
    return vis_arg_name(nt, ev[k]);
  }
  return NULL;
}
static int lr_body_word_cside(const NodeTable *nt, int node);
static int lr_word_stmt_cell(Compiler *c, const int *par, int np, int node);
/* ...may word node keep a write of a visibility cell where it runs (a placed word, lr_word_stmt_cell)? */
static int lr_word_cellable(Compiler *c, int node) {
  int np = 0;
  const int *par = elab_node_parents(c, &np);
  return elab_point_of(c, node).region >= 0 && lr_word_stmt_cell(c, par, np, node);
}
/* See analyze.h. */
int elab_word_has_cell(Compiler *c, int node, int cls) {
  for (int k = 0, n = elab_word_elems(c->nt, node); k < n; k++)
    if (elab_word_elem_cell(c, node, cls, k)) return 1;
  return 0;
}
static int lr_word_reach(Compiler *c, int node, int cls, int sg, int *copies, int *gate) {
  const NodeTable *nt = c->nt;
  *copies = 1;
  if (gate) *gate = INT_MAX;
  if (!lr_word_reach_limits(nt, node)) return INT_MAX;
  int mf = lr_word_is_mf(nt, node), cside = lr_body_word_cside(nt, node);   /* (a class-method word acts on the class side wherever it stands) */
  if (mf) {
    *copies = 0;
    if (sg || cls < 0 || cls >= c->nclasses || !comp_class_is_module(c, &c->classes[cls])) return LR_MF_INERT;
  }
  LrStmt f;
  const LrStmt *st = lr_form_stmt(c, node, &f);
  if (st && st->unsure && !st->skip) return *copies = 1, INT_MAX;   /* (a word not known to run or not: every name, as before) */
  /* (a word that runs whole ends the program where it raises: the names past it are no one's to read, and the record
     cannot tell every method, a native binding's or a builtin reopening's, so it has no reach; one in a rescued begin or
     a block, whose statement is partial, has) */
  if (!mf && !(st && st->fpartial) && !(gate && elab_word_has_cell(c, node, cls))) return INT_MAX;   /* (unless a name its run's cells decide, where it may end the run early: a rescue outside, an at_exit, an ensure sees the names past it as they were) */
  int skip, ac, arr, n = 0, hasdef = 0;
  const int *av = lr_word_operands(nt, node, &skip, &ac, &arr);
  for (int i = skip; i < ac; i++) hasdef |= nt_kind(nt, av[i]) == NK_DefNode;   /* (asked once: a word with no def argument has none to look for among its names) */
  for (int i = skip; i < ac; i++) {
    int en = 1;
    const int *ev = arr ? nt_arr(nt, av[i], "elements", &en) : &av[i];
    for (int k = 0; k < en; k++, n++) {
      /* (a def the word takes is a method of the side it acts on: `def m` for an instance word, `def self.m` for a
         class-method word; the other names a method the class has not, `private def self.m`) */
      int dr = nt_kind(nt, ev[k]) == NK_DefNode ? nt_ref(nt, ev[k], "receiver") : -1;
      int def = nt_kind(nt, ev[k]) == NK_DefNode && (cside ? dr >= 0 && nt_kind(nt, dr) == NK_SelfNode : dr < 0);
      const char *nm = nt_kind(nt, ev[k]) == NK_DefNode ? nt_str(nt, ev[k], "name") : vis_arg_name(nt, ev[k]);
      if (!nm && !mf) return *copies = 1, INT_MAX;
      /* (module_function's own lookup, from the module's origin: elab_module_has_method) */
      if (!nm) return n;
      if (def || (hasdef && lr_word_defines(nt, node, nm, cside))) continue;
      if (mf) { if (!elab_module_has_method(c, cls, nm)) return n; continue; }
      int has = lr_has_state(c, cls, cside ? 1 : sg, nm, elab_point_of(c, node), 0);
      /* (a name the run's cells decide is no end of the reach where the word's entries can keep a visibility cell: the word
         changes the names from the first such on only where they are present, and raises NameError for one that is not) */
      if (has == LR_HAS_CELL && gate && !cside && !sg && lr_word_cellable(c, node)) { if (*gate == INT_MAX) *gate = n; continue; }
      if (has != 1) return n;
    }
  }
  *copies = !mf || !arr;
  return n;
}

/* See analyze.h. */
int elab_word_elem_cell(Compiler *c, int node, int cls, int k) {
  int def = 0;
  const char *nm = c->lrec && c->lrec->recorded && cls >= 0 ? elab_word_elem(c->nt, node, k, &def) : NULL;
  return nm && !def && !lr_body_word_cside(c->nt, node) && !lr_word_is_mf(c->nt, node) && !lr_word_defines(c->nt, node, nm, 0) &&
         lr_word_cellable(c, node) && lr_has_state(c, cls, 0, nm, elab_point_of(c, node), 0) == LR_HAS_CELL;
}

/* ...does the reach (lr_word_reach) of word node end at a name the record knows no method of at the word's point (a name the
   word raises NameError for: the names past it stay as they were), not at one it merely cannot tell? */
static int lr_word_end_missing(Compiler *c, int node, int cls, int sg, int reach) {
  int def = 0;
  const char *nm = reach >= 0 && reach != INT_MAX ? elab_word_elem(c->nt, node, reach, &def) : NULL;
  return nm && !def && !lr_word_defines(c->nt, node, nm, lr_body_word_cside(c->nt, node)) &&
         lr_has_state(c, cls, lr_body_word_cside(c->nt, node) ? 1 : sg, nm, elab_point_of(c, node), 0) < 0;
}
static const char *lr_word_name(const NodeTable *nt, int word, int k, int defs);
/* ...does such a word name class methods (private_class_method, public_class_method)? */
static int lr_body_word_cside(const NodeTable *nt, int node) {
  return class_method_vis_of_name(vis_word_call(nt, node, NULL)) != 0;
}
/* ...the k-th literal name such a word takes (its arguments, an array's
   elements in their place; with defs a class-method word's defs too, whose
   versions are public, as lr_call records the word placed), NULL past the
   last */
static const char *lr_word_name(const NodeTable *nt, int word, int k, int defs) {
  int an = nt_ref(nt, word, "arguments"), ac = 0, skip = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  int cside = class_method_vis_of_name(vis_word_call(nt, word, &skip)) != 0;
  for (int i = skip; i < ac; i++) {
    int en = 1;
    const int *ev = nt_kind(nt, av[i]) == NK_ArrayNode ? nt_arr(nt, av[i], "elements", &en) : &av[i];
    for (int j = 0; j < en; j++) {
      const char *nm = defs && cside && nt_kind(nt, ev[j]) == NK_DefNode ? nt_str(nt, ev[j], "name") : vis_arg_name(nt, ev[j]);
      if (nm && !k--) return nm;
    }
  }
  return NULL;
}
/* ...the class and side such a word at node acts on, as lr_body_frame
   reads self there (e: the statement the receivers are read at, -1 for
   none): an instance word the instance side of the class self is (in a
   `class << x` body, x's singleton: the class side), a class-method word
   the class side of the class self is (none in a `class << x` body, whose
   self is a singleton class). *cls below LR_MAIN for none. */
static void lr_word_side(Compiler *c, const int *par, int n, int node, int e, int *cls, int *sg) {
  int fs, pend = lr_bform_pending(c->lrec);
  *cls = lr_body_frame(c, par, n, node, e, 1, &fs, NULL);
  *sg = fs == LR_FS_SCLASS || fs == LR_FS_IEVAL_SCLASS;
  if (lr_body_word_cside(c->nt, node)) {
    if (fs != LR_FS_NONE) *cls = LR_UNKNOWN_CLASS, lr_bform_miss(c->lrec, pend);
    *sg = 1;
  }
}

/* Does node stand in a method's body: a def's, or a define_method's or define_singleton_method's block's, with no
   class or module body between (a block a class body hands a method that yields is none: the class body's
   statement it splices into stays its form)? A copy no file's root reaches is in the body of the node it copies,
   as for lr_body_def. */
static int lr_in_method_body(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const int *par = lr_par(c, 1);
  int n = c->lrec->n;
  for (int depth = 0; node >= 0 && node < n && depth < 64; depth++) {
    int a = node;
    for (int p = par[a]; p >= 0 && p < n; a = p, p = par[p]) {
      NodeKind k = nt_kind(nt, p);
      if (k == NK_DefNode) return 1;
      if (nt_is_class_or_mod_kind(k)) return 0;
      if (k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p &&
          (is_define_method_name(nt_str(nt, par[p], "name")) || is_define_singleton_method_name(nt_str(nt, par[p], "name"))))
        return 1;
    }
    int o = par[a] < 0 ? nt_clone_source(nt, a) : -1;
    node = o < a ? o : -1;
  }
  return 0;
}
/* A definer call a method's body runs (lr_in_method_body) that makes versions of its own (lr_body_versions), as a
   def does: define_method or define_singleton_method with a literal name and a literal block, an attr_* with
   literal names, each on no receiver or self. Its kind (LR_DEFINE_METHOD; LR_READER for an attr_*, whose writers
   it makes too), else -1. A Proc or Method value for a body, a computed name, a receiver of any other kind make
   none, nor does a name whose writer's name would not fit ELAB_FORM_NAME_CAP. */
static int lr_body_call(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_kind(nt, node) == NK_CallNode ? nt_str(nt, node, "name") : NULL;
  int rv = nm ? nt_ref(nt, node, "receiver") : -1, an = nm ? nt_ref(nt, node, "arguments") : -1, ac = 0, bk = nm ? nt_ref(nt, node, "block") : -1;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (ac < 1 || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) return -1;
  int kind = -1;
  if (is_define_method_name(nm) || is_define_singleton_method_name(nm))
    kind = ac == 1 && vis_arg_name(nt, av[0]) && bk >= 0 && nt_kind(nt, bk) == NK_BlockNode ? LR_DEFINE_METHOD : -1;
  else if (is_attr_name(nm) && bk < 0) {
    kind = LR_READER;
    for (int i = 0; i < ac; i++)
      if (!vis_arg_name(nt, av[i]) || strlen(vis_arg_name(nt, av[i])) + 2 > ELAB_FORM_NAME_CAP) kind = -1;   /* (`x=` in a buffer) */
  }
  return kind >= 0 && lr_in_method_body(c, node) ? kind : -1;
}
/* ...the class and side it defines on, as lr_body_frame reads self there (e as for lr_word_side): the instance
   side of the class self is, for a define_singleton_method that class's singleton (none in a `class << x` body,
   whose self is a singleton class) */
static void lr_call_side(Compiler *c, const int *par, int n, int node, int e, int *cls, int *sg) {
  int fs, pend = lr_bform_pending(c->lrec);
  *cls = lr_body_frame(c, par, n, node, e, 1, &fs, NULL);
  *sg = fs == LR_FS_SCLASS || fs == LR_FS_IEVAL_SCLASS;
  if (is_define_singleton_method_name(nt_str(c->nt, node, "name"))) {
    if (fs != LR_FS_NONE) *cls = LR_UNKNOWN_CLASS, lr_bform_miss(c->lrec, pend);
    *sg = 1;
  }
}
/* ...the k-th name it defines (an attr_accessor's reader, then its writer, `x=`, in buf; *writer, where set, says
   which), NULL past the last */
const char *elab_call_form_name(const NodeTable *nt, int node, int k, char *buf, size_t nb, int *writer) {
  const char *nm = nt_str(nt, node, "name");
  int an = nt_ref(nt, node, "arguments"), ac = 0, rd = !is_attr_name(nm) || !is_attr_writer_family(nm) || is_attr_reader_family(nm);
  int wr = is_attr_name(nm) && is_attr_writer_family(nm), per = rd + wr;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (!is_attr_name(nm)) ac = ac > 0;
  if (k >= ac * per) return NULL;
  const char *a = vis_arg_name(nt, av[k / per]);
  if (writer) *writer = !rd || k % per == 1;
  if (rd && k % per == 0) return a;
  return a && snprintf(buf, nb, "%s=", a) < (int)nb ? buf : NULL;
}

/* The history a definer at node (no point) writes: def node d's, by its
   receiver (`def K.m`: K's singleton; `def self.m`: self's class's, where
   self is one) or its frame (lr_body_frame), in *cls and *sg (main's, of a
   def in a top-level method's body: Object's public method); a visibility
   word's (lr_body_word), the instance side of the class self is (in a
   `class << x` body, x's singleton: the class side); a definer call's
   (lr_body_call), lr_call_side's; 0 where the record
   cannot tell, or where the class's chain is not one the record
   holds to its end, on facts that cannot change later (lr_chain_open: a
   class a builder call makes, whose calls are not ordered against
   versions). walk: asked while the walk records (lr_def_held), where a
   class it has not opened yet answers no, so every class on the chain is
   opened already; the finished record (lr_body_versions) holds a class a
   builder makes with no block too (`S = Struct.new(:a)`). */
static int lr_body_target(Compiler *c, const int *par, int n, int d, int walk, int *cls, int *sg) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  int e = d >= 0 && d < r->n ? r->at[d] : -1, rv = nt_ref(nt, d, "receiver"), rk = rv >= 0 ? nt_def_receiver(nt, rv) : -1, fs;
  if (e < 0) return 0;
  if (nt_kind(nt, d) == NK_CallNode && lr_body_call(c, d) >= 0) lr_call_side(c, par, n, d, e, cls, sg);
  else if (nt_kind(nt, d) == NK_CallNode) lr_word_side(c, par, n, d, e, cls, sg);
  else if (rk >= 0) *cls = nt_kind(nt, rk) == NK_SelfNode ? lr_body_self(c, par, n, d, e) : lr_body_const(c, rk, e, walk), *sg = 1;
  else *cls = lr_body_frame(c, par, n, d, e, 0, &fs, NULL), *sg = fs != LR_FS_NONE;
  if (*cls < LR_MAIN || lr_chain_open(c, *cls)) return 0;
  for (int a = *cls, k = 0; walk && a >= 0 && a < c->nclasses && k < lr_chain_bound(c); a = lr_super(c, a), k++) {
    const LrClass *kc = lr_class(r, a);
    if (!c->classes[a].is_builtin_const && (!kc || !kc->nopen)) return 0;
  }
  return 1;
}

/* The visibility (BVIS_*, not public) the word that takes def node d gives it (`private def m`, or a literal send
   of one, `send(:private, def m)`: vis_word_call, on self), else 0: none where self at the word is an object (an
   instance method's body, a define_method's block: the word is Module's and raises there, and the def stays
   public) */
static int lr_body_def_word(Compiler *c, const int *par, int n, int d) {
  const NodeTable *nt = c->nt;
  int a = d < n ? par[d] : -1, w = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1, fs;
  int rv = w >= 0 && nt_kind(nt, w) == NK_CallNode ? nt_ref(nt, w, "receiver") : -1;
  if (w < 0 || nt_kind(nt, w) != NK_CallNode || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) return 0;
  lr_body_frame(c, par, n, w, -1, 1, &fs, NULL);
  if (fs == LR_FS_OBJECT) return 0;
  const char *wn = vis_word_call(nt, w, NULL);
  int v = wn ? visibility_of_name(wn) : 0;
  return v != BVIS_PUBLIC ? v : 0;
}
/* The visibility def node d, which a body around it makes (lr_body_around),
   has where it runs (BVIS_*): a visibility word's that takes it
   (lr_body_def_word), else for a def with no receiver the last bare word
   before it in its statement list (`private` then `def m`) unless a
   method's body holds the list (blocks and lambdas between count as the
   frame around them: in a method a bare word only warns), else private for
   an instance method CRuby makes private (initialize and its kin), else
   public. */
static int lr_body_def_vis(Compiler *c, const int *par, int n, int d, int sg) {
  const NodeTable *nt = c->nt;
  int v = lr_body_def_word(c, par, n, d);
  if (v) return v;
  int a = d < n ? par[d] : -1, w = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1;
  if (lr_kin_name(nt_str(nt, d, "name"), sg)) return BVIS_PRIVATE;
  int s = w >= 0 ? w : d, l = s < n ? par[s] : -1, f = l, m = 0, sec = BVIS_PUBLIC;
  while (f >= 0 && f < n && !nt_is_scope_owner_kind(nt_kind(nt, f))) f = par[f];
  const int *st = l >= 0 && nt_kind(nt, l) == NK_StatementsNode && (f < 0 || f >= n || nt_kind(nt, f) != NK_DefNode)
                      ? nt_arr(nt, l, "body", &m) : NULL;
  for (int i = 0; nt_ref(nt, d, "receiver") < 0 && i < m && st[i] != s; i++)
    if (nt_kind(nt, st[i]) == NK_CallNode && nt_ref(nt, st[i], "receiver") < 0 && nt_ref(nt, st[i], "arguments") < 0) {
      int v = visibility_of_name(nt_str(nt, st[i], "name"));
      if (v) sec = v;
    }
  return sec;
}
/* ...is it public, as a body's version must be (lr_method)? The call plan
   answers no other visibility of a body's version yet, so such a def keeps
   the form it has where the record holds no body versions. */
static int lr_body_def_public(Compiler *c, const int *par, int n, int d, int sg) {
  return lr_body_def_vis(c, par, n, d, sg) == BVIS_PUBLIC;
}
/* The program's entries, by name, that bar a body's version of the name
   (lr_body_def_version): the ones the call plan cannot answer as versions
   next to a body's version. Anywhere in the program, a body or the top
   level, any class, either side: initialize and its kin
   (lr_kin_name), a `def self.m`, an alias or an undef that lands on main
   (lr_frame_main: main's singleton's method, or Object's private method,
   whatever word takes it; a `def m` there is a version of main's history), the
   names a visibility word takes (on self) that is no body's version (one
   at the top level, one with a name only the run spells, module_function,
   which copies; a body's `private`, `public` or `protected` with literal
   names is one, lr_body_word), and
   an entry that is not public where it runs (`private attr_reader :m`, or
   one after `private`). In a body (lr_body_around), also every other entry
   it makes: an alias, an undef, an accessor, a define_method,
   define_singleton_method, remove_method or undef_method, on self. At the
   top level such an entry is a version at its point, which the plan
   answers, but for an alias of a name the index holds: it takes that
   one's visibility. An accessor's entry may write name= too (attr). A name
   only the run time spells is none: the record holds no entry of it. Made
   at the first ask while the walk records and again once the walk is done
   (r->walk), when no entry may be new (lr_bform_check). */
static int lr_bform_cmp(const void *a, const void *b) {
  return strcmp(((const struct LrBodyForm *)a)->name, ((const struct LrBodyForm *)b)->name);
}
static void lr_bform_add(LoadRecord *r, int *cap, const char *name, int node, int attr, int hdr, const char *via) {
  if (!name) return;
  if (r->nbform == *cap) r->bform = sp_xrealloc(r->bform, sizeof *r->bform * (size_t)(*cap = *cap ? 2 * *cap : 64));
  r->bform[r->nbform++] = (struct LrBodyForm){ name, via, node, hdr, (unsigned char)attr, 0 };
}
/* ...the first entry of the name spelled by name's first len bytes, NULL for none */
static const struct LrBodyForm *lr_bform_first(const LoadRecord *r, const char *name, size_t len) {
  int lo = 0, hi = r->nbform;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2, d = strncmp(r->bform[mid].name, name, len);
    if (!d && r->bform[mid].name[len]) d = 1;   /* (a longer name sorts after) */
    if (d < 0) lo = mid + 1;
    else hi = mid;
  }
  return lo < r->nbform && !strncmp(r->bform[lo].name, name, len) && !r->bform[lo].name[len] ? &r->bform[lo] : NULL;
}
/* ...a bar the walk's index (lr_body_forms) makes of an entry in the class body of header node reads the class as not
   recorded yet, so it is pending on that header: it bars while the walk has not opened it, and is asked again once
   it has (lr_bform_live), for the entries in the class to answer as the finished record's index has them. Noted
   while the index is made, and while an entry is asked again */
static void lr_bform_miss(LoadRecord *r, int header) {
  if (r) r->bform_pend = header;
}
/* ...the header noted so far (lr_bform_miss puts it back) where the frame the walk read it for is not the one its answer names (an
   object's frame, a singleton class's, the class side of a word that has none): the mark belongs to the class the
   answer is */
static int lr_bform_pending(const LoadRecord *r) {
  return r ? r->bform_pend : -1;
}
static int lr_bform_has(const LoadRecord *r, const char *name) {
  return name && lr_bform_first(r, name, strlen(name));
}
/* ...the index made once the walk is done holds no entry the walk's did
   not: a yes the walk gave (lr_body_holds) is the answer of the whole
   record, so an entry grafted after the walk asked could not bar it */
static void lr_bform_check(const struct LrBodyForm *old, int nold, const LoadRecord *r) {
  for (int i = 0; i < r->nbform; i++) {
    const struct LrBodyForm *f = nold ? bsearch(&r->bform[i], old, (size_t)nold, sizeof *old, lr_bform_cmp) : NULL;
    while (f && f > old && !strcmp(f[-1].name, r->bform[i].name)) f--;
    while (f && f < old + nold && !strcmp(f->name, r->bform[i].name) && f->node != r->bform[i].node) f++;
    if (f && f < old + nold && f->node == r->bform[i].node && !f->gone) continue;
    fprintf(stderr, "spinel: internal error: an entry of %s the walk's index of version bars lacks (lr_body_forms)\n", r->bform[i].name);
    exit(1);
  }
}
/* ...does an entry at node with no receiver (or self) land on main, as
   lr_body_frame climbs to it: no class or module body, `class << x` body
   or frame-opening block (a class_eval's, a builder's) around it, only
   method, lambda and block bodies, which keep the scope they are written
   in? Such an entry is Object's private method main answers (an alias, an
   undef) or main's singleton's (`def self.m`), on a path the call plan
   answers no body's version over (the main-object readers); a `def m` is a
   version of main's history, which the plan answers as Object's. A `module Kernel` def hoisted to the
   top level (desugar_kernel_reopen, kernel_def) is Kernel's entry, with
   Kernel's visibility (lr_kernel_copy), which its caller leaves out. */
static int lr_frame_main(const NodeTable *nt, const int *par, int n, int node) {
  for (int v = node, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
    NodeKind k = nt_kind(nt, p);
    if ((nt_is_module_body_kind(k)) && nt_ref(nt, p, "body") == v) return 0;
    if (k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p && elab_opens_frame(nt, par[p])) return 0;
  }
  return 1;
}
/* ...does the tree spell the class self is at a body's word at node (lr_body_frame reading no receiver: a class or
   module body, a `class << self`, `def self.m` and self's eval blocks around those), on a chain the record holds
   (lr_body_target)? Such a word's target is known where it runs, so it is a version; any other word bars its names:
   it would be neither, and run from the start where the record holds no versions (lr_unplaced_words). */
static int lr_body_word_frame(Compiler *c, const int *par, int n, int node) {
  int cls, sg;
  lr_word_side(c, par, n, node, -1, &cls, &sg);
  return cls >= 0 && !lr_chain_open(c, cls);
}
/* ...or does a bar keep the word's names in the form they have where the record holds no body versions? One:
   the program defines method_missing or respond_to_missing? (mm): the entry's else arm and the presence
   readers answer from the table there, and a word's version leaves the name out of it, so a call after the
   word would reach the method, not method_missing (dropped once those read the cells). A word on a module's
   method is a version as any other: the copies an include, extend or prepend makes are the module's def
   versions, whose arms read the module's visibility cell the word writes. */
static int lr_call_defines(Compiler *c, const char *nm, int direct, int depth, int plain);
static int lr_marshal_load(Compiler *c, int n);
/* ...is call n a class_eval, class_exec, module_eval or module_exec with a literal block and no argument (`C.class_eval { def zz; end }`),
   of the builtin (no method of the program's takes the name)? It runs its block with the class as self and does nothing else of its
   own: what it defines is what its block does, which the walk over its parts reads (a def in it is the record's body version where
   held, any other form is asked as it stands) */
static int lr_block_eval(Compiler *c, int n) {
  return class_eval_block(c->nt, n) >= 0 && !lr_named(c, nt_str(c->nt, n, "name"));
}
/* ...does the method body around node (lr_body_around; none: yes) call only
   code the record can follow? Each call it makes itself (in no def nested
   in it, nor a word it holds: those are its own entries) is asked what the
   methods it may run may do, read from the tree (lr_call_defines with
   LR_DEFINES_TREE); a super or a yield is code it cannot follow. A body
   whose call may reach a send, a super, a yield, an eval or a definition
   form that way is followed as one that may do anything: a non-public
   entry it makes is no body's version, the readers its calls reach
   answering from the start,
   whose answer for a version is its own visibility where CRuby has no
   method yet. So a non-public def or a word in such a body bars its names,
   which keep the public answer they have where the record holds no body
   versions (dropped once those calls are followed as plain calls are).
   Kept by the body (LR_KEY_DEFINES, "follows"). */
static int lr_body_followed(Compiler *c, const int *par, int n, int node) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  int body = lr_body_around(nt, par, n, node);
  if (body < 0) return 1;
  const LrHist *h = lr_hist(r, LR_KEY_DEFINES, body, "follows", 0);
  if (h && h->n) return h->v[h->n - 1].vis;
  int m = 0, ok = 1, *ids = nt_subtree_ids((NodeTable *)nt, &body, 1, &m);
  for (int i = 0; i < m && ok; i++) {
    int id = ids[i], own = 1;
    NodeKind k = nt_kind(nt, id);
    if (!nt_is_multi_src_kind(k)) continue;
    for (int v = id; own && v >= 0 && v < n && v != body; v = par[v])
      own = v == id || (nt_kind(nt, v) != NK_DefNode && !(nt_kind(nt, v) == NK_CallNode && lr_body_word(nt, v)));
    if (!own || (k == NK_CallNode && lr_body_word(nt, id))) continue;
    ok = k == NK_CallNode && (lr_block_eval(c, id) || lr_call_defines(c, nt_str(nt, id, "name"), LR_DEFINES_TREE, 0, lr_marshal_load(c, id)) != LR_OPAQUE_DEFINES);
  }
  free(ids);
  lr_version(r, LR_KEY_DEFINES, body, "follows", (LrDef){ body, LR_OPAQUE, (unsigned char)ok, 0, 0, NULL });
  return ok;
}
/* What the tree holds that the bars of lr_body_forms ask of each word and
   def, read in one walk over it (lr_body_names_read), so that each ask is a
   lookup, not a walk of its own:
   - mm: a def of method_missing or respond_to_missing?;
   - own: by name, 4 * class + 2 * side (the class side 1) + writer (1: an
     attr_writer's or attr_accessor's `name=`) of each class that defines the
     name itself, where lr_body_frame places it: a def, an attribute, a
     define_method, an alias_method or an alias;
   - mod: the names a module body defines so;
   - cread, lists: the names a reader that reads no class-side version
     names, and whether a list of an object's methods the cells do not
     answer is anywhere (lr_cside_unfollowed);
   - sites: by name, each call of the name on a constant, or with no
     receiver directly in a class body, as the constant receiver or the
     class header (whose self is the class the path lr_body_ref_key or
     lr_body_key gives is); unsure: the names called otherwise (on another
     receiver, on self in a method or a block, through a send, a Method, a
     block-pass symbol, an alias, a super in a def of the name); dyn: a
     send or a Method maker of a name the tree does not spell;
   - cw: the constant names a write other than a class or module header
     binds (a constant write or target, a const_set, a remove_const or an
     autoload naming it); copen: one that may bind any (a computed name, a
     send of those, a const_missing, a String eval);
   - hkey: by name, the class and module headers, whose lexical paths
     (lr_body_key, kept in keys once kdone marks them asked; hid: by node,
     1 + the header's place in hkey) are the classes the bars compare, so that no answer waits for
     what the walk has reached;
   - subs: the paths a class header's superclass constant names
     (lr_body_ref_key); subany: a superclass constant the tree does not fix;
     anon: a superclass no constant names, a Class.new with a superclass, a
     dup or a clone of a constant (a class the tree names no superclass of);
   - untold: the names a call on a receiver other than self calls (a
     public_send's, the name it sends) in a block whose self nothing tells
     (cplan_block_self_untold), of the names a method body's protected word
     or def names (prot); defd: every name a definition above makes,
     wherever it is */
typedef struct LrBodyNames {
  ANameIndex own, sites, hkey;
  ANameHash cread, unsure, cw, subs, prot, untold, defd;
  const int *par;
  char **keys;
  unsigned char *kdone;
  int n, *hid, mm, lists, dyn, anon, copen, subany, osg;
} LrBodyNames;
/* ...the last segment of the constant cp spells (NULL for no constant) */
static const char *lr_leaf(const NodeTable *nt, int cp) {
  NodeKind k = cp >= 0 ? nt_kind(nt, cp) : NK_NilNode;
  const char *s = nt_is_const_ref_kind(k) ? lr_written_name(nt, cp) : NULL;
  const char *q = s ? strrchr(s, ':') : NULL;
  return q ? q + 1 : s;
}
/* ...the class node whose body node sits in directly, with no method,
   block or `class << x` around it there (-1 for none) */
static int lr_body_header(const NodeTable *nt, const int *par, int n, int node) {
  for (int v = node, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ClassNode) return nt_ref(nt, p, "body") == v ? p : -1;
    if (k == NK_ModuleNode || k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode || k == NK_SingletonClassNode) return -1;
  }
  return -1;
}
/* ...a definition of name nm at node, on the class lr_body_frame places it
   on (self: as where self is, a call's or a `def self.m`'s; -1, none the
   tree spells: only the name is read), on its class side for a
   `def self.m` (sg) or in a `class << self` */
static void lr_body_names_own(Compiler *c, const int *par, int n, int node, int self, int sg, const char *nm, int w, LrBodyNames *x) {
  c->lrec->bform_pend = -1;
  int fs = LR_FS_NONE, cls = nm && self >= 0 ? lr_body_frame(c, par, n, node, -1, self, &fs, NULL) : -1, h = c->lrec->bform_pend;
  int side = 2 * (sg || fs == LR_FS_SCLASS || fs == LR_FS_IEVAL_SCLASS) + w;
  if (nm) anh_add(&x->defd, nm);
  if (cls >= 0 && cls < c->nclasses) ani_add(&x->own, nm, 4 * cls + side);
  else if (nm && cls == LR_UNKNOWN_CLASS && h >= 0) ani_add(&x->own, nm, -1 - (4 * h + side));   /* (by header, read when asked) */
}
static int lr_defines_const_missing(const NodeTable *nt, int id);
static const char *lr_body_ref_key(Compiler *c, LrBodyNames *x, const char *leaf, int depth);
/* ...the lexical path ("A::K") of the class or module header h, which is one
   class wherever it is written: the enclosing header's path and the name h
   writes, or the path a rooted name (`::A::K`) or a top-level qualified one
   whose first segment is a top-level header's spells. NULL where the tree
   does not fix it: a segment a write other than a header binds (cw), any
   constant where one may bind any name (copen), a path on an expression,
   a qualified name in a nesting, a header in a `class << x` */
static const char *lr_body_key(Compiler *c, LrBodyNames *x, int h, int depth) {
  const NodeTable *nt = c->nt;
  int i = h >= 0 && h < x->n ? x->hid[h] - 1 : -1;
  if (i < 0 || x->copen || depth > 16) return NULL;
  if (x->kdone[i]) return x->keys[i];
  x->kdone[i] = 1;
  int enc = -1, seg[16], ns = 0, lexical = 0;   /* lexical: the path's first segment is a bare name */
  for (int p = x->par[h]; p >= 0 && p < x->n && enc < 0; p = x->par[p]) {
    if (nt_kind(nt, p) == NK_SingletonClassNode) return NULL;
    if (nt_is_class_or_mod_kind(nt_kind(nt, p))) enc = p;
  }
  for (int v = nt_ref(nt, h, "constant_path"); ; v = nt_ref(nt, v, "parent")) {
    NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
    if ((!nt_is_const_ref_kind(vk)) || ns == 16 || !lr_leaf(nt, v) || anh_has(&x->cw, lr_leaf(nt, v))) return NULL;
    seg[ns++] = v;
    if ((lexical = vk == NK_ConstantReadNode) || nt_ref(nt, v, "parent") < 0) break;
  }
  const char *first = lr_leaf(nt, seg[ns - 1]), *fk = lexical && ns > 1 && enc < 0 ? lr_body_ref_key(c, x, first, depth + 1) : NULL;
  const char *pre = lexical && enc >= 0 ? lr_body_key(c, x, enc, depth + 1) : NULL;
  if ((lexical && ns > 1 && (!fk || !sp_streq(fk, first))) || (lexical && enc >= 0 && !pre)) return NULL;
  size_t len = pre ? strlen(pre) : 0, at = 0;
  for (int j = 0; j < ns; j++) len += strlen(lr_leaf(nt, seg[j])) + 2;
  char *k = sp_xmalloc(len + 1);
  if (pre) at += (size_t)sprintf(k, "%s", pre);
  for (int j = ns - 1; j >= 0; j--) at += (size_t)sprintf(k + at, "%s%s", at ? "::" : "", lr_leaf(nt, seg[j]));
  return x->keys[i] = k;
}
/* ...the path of the class every constant named leaf the program binds is
   (lr_body_key: each a header's, all one path; "" for only the core
   class or module of the name), or NULL for none the tree fixes */
static const char *lr_body_ref_key(Compiler *c, LrBodyNames *x, const char *leaf, int depth) {
  if (!leaf || x->copen || anh_has(&x->cw, leaf)) return NULL;
  const char *k = NULL;
  for (int i = ani_first(&x->hkey, leaf); i < x->hkey.n && sp_streq(x->hkey.e[i].name, leaf); i++) {
    const char *ki = lr_body_key(c, x, x->hkey.e[i].v, depth);
    if (!ki || (k && !sp_streq(k, ki))) return NULL;
    k = ki;
  }
  int core = is_builtin_class_name(leaf) || is_builtin_module_const_name(leaf);
  if (core && k && !sp_streq(k, leaf)) return NULL;
  return k ? k : core ? "" : NULL;
}
/* The facts cplan_block_self_untold asks of the tree (CplanTreeFacts) */
typedef struct LrBodyFacts { Compiler *c; LrBodyNames *x; } LrBodyFacts;
/* ...may the program define a method nm: a def, an attribute, a
   define_method, an alias_method or an alias of the name anywhere, or a
   method_missing? */
static int lr_body_names_takes(const void *ctx, const char *nm) {
  const LrBodyNames *x = ((const LrBodyFacts *)ctx)->x;
  return !nm || x->mm || anh_has(&x->defd, nm);
}
static int lr_body_cmethod(const NodeTable *nt, const int *par, int n, int node);
static int lr_body_header_subclassed(Compiler *c, LrBodyNames *x, int d, const char **dk);
/* ...may a class of the program's have as its superclass the class whose
   class method holds node (lr_body_header_subclassed; yes outside one)? */
static int lr_body_names_subclassed(const void *ctx, int node) {
  const LrBodyFacts *f = ctx;
  int d = lr_body_cmethod(f->c->nt, f->x->par, f->x->n, node);
  return d < 0 || lr_body_header_subclassed(f->c, f->x, d, NULL);
}
/* ...a call of nm at node id, on a receiver other than self: untold where nm is a protected name of prot and the
   call sits in a block whose self nothing tells (cplan_block_self_untold) */
static void lr_body_untold_call(Compiler *c, const int *par, int n, int id, const char *nm, LrBodyNames *x, const CplanTreeFacts *tf) {
  if (nm && anh_has(&x->prot, nm) && !anh_has(&x->untold, nm) && cplan_block_self_untold(c, par, n, id, tf)) anh_add(&x->untold, nm);
}
/* ...may recv, the receiver of a singleton definer (`def x.m`, `class << x`, `x.define_singleton_method`, `x.extend`
   and the other calls that reach its singleton, is_singleton_reach_call), hold an object: neither self nor a
   constant the program never writes (a class's or a module's)? */
static int lr_body_object_recv(const NodeTable *nt, const LrBodyNames *x, int recv) {
  NodeKind k = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  return k != NK_SelfNode && ((!nt_is_const_ref_kind(k)) || anh_has(&x->cw, lr_leaf(nt, recv)));
}
static void lr_body_names_read(Compiler *c, const int *par, int n, LrBodyNames *x) {
  const NodeTable *nt = c->nt;
  *x = (LrBodyNames){ 0 };
  for (int id = 0; id < n; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_DefNode) {
      const char *dn = nt_str(nt, id, "name");
      int dr = nt_ref(nt, id, "receiver");
      x->mm |= is_method_missing_name(dn);
      if (dr < 0 && lr_body_def(nt, par, n, id) >= 0 && lr_body_def_vis(c, par, n, id, 0) == BVIS_PROTECTED) anh_add(&x->prot, dn);
      lr_body_names_own(c, par, n, id, dr < 0 ? 0 : nt_kind(nt, dr) == NK_SelfNode ? 1 : -1, dr >= 0, dn, 0, x);
    }
    else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name"), on = nt_ref(nt, id, "old_name");
      lr_body_names_own(c, par, n, id, 0, 0, nn >= 0 ? vis_arg_name(nt, nn) : NULL, 0, x);
      if (on >= 0 && vis_arg_name(nt, on)) anh_add(&x->unsure, vis_arg_name(nt, on));
    }
    else if (nt_is_super_kind(k)) {
      for (int p = par[id]; p >= 0 && p < n; p = par[p])
        if (nt_kind(nt, p) == NK_DefNode) { anh_add(&x->unsure, nt_str(nt, p, "name")); break; }
    }
    else if (k == NK_BlockArgumentNode) {
      int ex = nt_ref(nt, id, "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode && vis_arg_name(nt, ex)) anh_add(&x->unsure, vis_arg_name(nt, ex));
    }
    else if (nt_is_class_or_mod_kind(k)) {
      int sp = k == NK_ClassNode ? nt_ref(nt, id, "superclass") : -1;
      if (sp >= 0 && !lr_leaf(nt, sp)) x->anon = 1;
      const char *hl = lr_leaf(nt, nt_ref(nt, id, "constant_path"));
      if (hl) ani_add(&x->hkey, hl, id);
    }
    else if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode ||
             k == NK_ConstantOperatorWriteNode || k == NK_ConstantTargetNode || k == NK_ConstantPathTargetNode)
      anh_add(&x->cw, nt_str(nt, id, "name"));
    else if (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
             k == NK_ConstantPathOperatorWriteNode)
      anh_add(&x->cw, nt_str(nt, nt_ref(nt, id, "target"), "name"));
    x->copen |= lr_defines_const_missing(nt, id);
    if (k != NK_CallNode) continue;
    const char *cn = nt_str(nt, id, "name");
    int rv = nt_ref(nt, id, "receiver"), ac = 0, rself = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
    const int *av = call_args(nt, id, &ac);
    const char *a0 = ac >= 1 ? vis_arg_name(nt, av[0]) : NULL, *rl = lr_leaf(nt, rv);
    if (!cn) continue;
    if (lr_body_word(nt, id) == BVIS_PROTECTED && lr_body_def(nt, par, n, id) >= 0)
      for (int i = 0; lr_word_name(nt, id, i, 1); i++) anh_add(&x->prot, lr_word_name(nt, id, i, 1));
    /* (the definitions: attributes, define_method, alias_method) */
    if (rself && is_attr_name(cn))
      for (int i = 0; i < ac; i++) {
        if (!is_attr_writer_family(cn) || is_attr_reader_family(cn)) lr_body_names_own(c, par, n, id, 1, 0, vis_arg_name(nt, av[i]), 0, x);
        if (is_attr_writer_family(cn)) lr_body_names_own(c, par, n, id, 1, 0, vis_arg_name(nt, av[i]), 1, x);
      }
    if (rself && (is_define_method_name(cn) || is_alias_method_name(cn))) lr_body_names_own(c, par, n, id, 1, 0, a0, 0, x);
    if (is_alias_method_name(cn) && ac >= 2 && vis_arg_name(nt, av[1])) anh_add(&x->unsure, vis_arg_name(nt, av[1]));
    /* (the calls of a name, as a class method's) */
    if (rl) ani_add(&x->sites, cn, rv);
    else if (rself && lr_body_header(nt, par, n, id) >= 0) ani_add(&x->sites, cn, lr_body_header(nt, par, n, id));
    else anh_add(&x->unsure, cn);
    if (is_send_family(cn) || is_method_object_maker(cn)) {
      if (a0) anh_add(&x->unsure, a0);
      else x->dyn = 1;
    }
    if (rl && ((is_class_new(rl, cn) && ac > 0) || is_object_copy(cn))) x->anon = 1;
    /* (the constant writes a call makes) */
    if (is_const_set_name(cn) || is_remove_const_name(cn) || is_autoload_name(cn)) {
      if (a0) anh_add(&x->cw, a0);
      else x->copen = 1;
    }
    if ((is_send_family(cn) || is_method_object_maker(cn)) && (!a0 || is_const_set_name(a0) || is_remove_const_name(a0) || is_autoload_name(a0)))
      x->copen = 1;
    if (is_code_eval_name(cn) && ac > 0) x->copen = 1;
    /* (the readers that read no class-side version) */
    int q = is_method_presence_query(cn);
    if (q >= 2 && !is_instance_method_list(cn) && list_cells_shape(nt, id) != 1) x->lists = 1;
    /* (a Method maker that finds only public methods: method and its kin find one of any visibility) */
    if (is_public_method_lookup(cn) && a0 && !capture_cells_shape(nt, id)) anh_add(&x->cread, a0);
    /* (a respond_to? the cells do not answer, which answers from the table: on a constant or self, one of no cells
       shape, respond_to_cells_shape; on another value, one with no literal Symbol and include_all, whose class
       value's arms read no cells, respond_to_literal_shape) */
    if (is_respond_to_name(cn) && a0 && !(respond_to_cells_shape(nt, id) || (!rself && !nt_kind_is_constant(nt_kind(nt, rv)) && respond_to_literal_shape(nt, id))))
      anh_add(&x->cread, a0);
    /* (a sent reader, `K.send(:respond_to?, :m)`, reads no cell: its name, or every name for a list) */
    const char *rn = is_send_family(cn) ? a0 : NULL;
    if (rn && is_method_presence_query(rn) >= 2 && !is_instance_method_list(rn)) x->lists = 1;
    if (rn && (is_respond_to_name(rn) || is_public_method_lookup(rn)) && ac >= 2 && vis_arg_name(nt, av[1]))
      anh_add(&x->cread, vis_arg_name(nt, av[1]));
    /* (a call with a block binds no face entry: ct_vis_flags) */
    if (nt_ref(nt, id, "block") >= 0) anh_add(&x->cread, rn ? rn : cn);
  }
  /* (an object's singleton method or module: register_singleton_defs makes a class of it under the object's class
     once the record is made, whose arms do not read that class's body versions) */
  for (int id = 0; id < n && !x->osg; id++) {
    NodeKind k = nt_kind(nt, id);
    int rv = k == NK_DefNode ? nt_ref(nt, id, "receiver") : k == NK_SingletonClassNode ? nt_ref(nt, id, "expression") :
             k == NK_CallNode && is_singleton_reach_call(nt_str(nt, id, "name")) ? nt_ref(nt, id, "receiver") : -1;
    if (rv >= 0) x->osg = lr_body_object_recv(nt, x, k == NK_DefNode ? nt_def_receiver(nt, rv) : rv);
  }
  ani_sort(&x->own);
  ani_sort(&x->sites);
  ani_sort(&x->hkey);
  x->par = par; x->n = n;
  x->keys = sp_xcalloc((size_t)x->hkey.n + 1, sizeof *x->keys);
  x->kdone = sp_xcalloc((size_t)x->hkey.n + 1, 1);
  x->hid = sp_xcalloc((size_t)n + 1, sizeof *x->hid);
  for (int i = 0; i < x->hkey.n; i++) x->hid[x->hkey.e[i].v] = i + 1;
  /* (the classes a class of the program's may have as its superclass, once per build) */
  for (int i = 0; i < x->hkey.n; i++) {
    int h = x->hkey.e[i].v, sp = nt_kind(nt, h) == NK_ClassNode ? nt_ref(nt, h, "superclass") : -1;
    const char *sk = sp >= 0 && lr_leaf(nt, sp) ? lr_body_ref_key(c, x, lr_leaf(nt, sp), 0) : NULL;
    if (sp >= 0 && lr_leaf(nt, sp) && !sk) x->subany = 1;
    else if (sk && *sk) anh_add(&x->subs, sk);
  }
  /* (the calls of those names in a block whose self nothing tells: a call's own name, a public_send's the name it
     sends (a send's ignores the visibility), and the calls the syntax table says the node makes on a receiver, an
     op-assign's reader and writer, an index op-assign's [] and []=, a target's writer (nt_implied_calls)) */
  LrBodyFacts bf = { c, x };
  CplanTreeFacts tf = { lr_body_names_takes, lr_body_names_subclassed, &bf };
  for (int id = 0; x->prot.n && id < n; id++) {
    if (nt_kind(nt, id) == NK_CallNode) {
      const char *cn = nt_str(nt, id, "name");
      int rv = nt_ref(nt, id, "receiver");
      if (cn && is_public_send(cn)) cn = call_sent_name(nt, id, NULL);
      if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) lr_body_untold_call(c, par, n, id, cn, x, &tf);
    }
    NtImplied rb[16], *rows = rb;
    int nr = nt_implied_calls(nt, id, rb, 16);
    if (nr > 16) {
      rows = sp_xmalloc(sizeof *rows * (size_t)nr);
      nt_implied_calls(nt, id, rows, nr);
    }
    for (int i = 0; i < nr; i++)
      if (rows[i].operand != NTI_SELF && (rows[i].operand < 0 || nt_kind(nt, rows[i].operand) != NK_SelfNode))
        lr_body_untold_call(c, par, n, id, rows[i].name, x, &tf);
    if (rows != rb) free(rows);
  }
}
static void lr_body_names_free(LrBodyNames *x) {
  ani_free(&x->own); ani_free(&x->sites);
  anh_free(&x->cread); anh_free(&x->unsure); anh_free(&x->cw); anh_free(&x->subs);
  anh_free(&x->prot); anh_free(&x->untold); anh_free(&x->defd);
  for (int i = 0; x->keys && i < x->hkey.n; i++) free(x->keys[i]);
  ani_free(&x->hkey);
  free(x->keys); free(x->kdone); free(x->hid);
}
/* ...the attribute name a writer name `nm=` spells, in buf (NULL for a
   name that is no writer's) */
static const char *lr_writer_base(const char *nm, char *buf, size_t cap) {
  size_t ln = strlen(nm);
  if (ln < 2 || ln >= cap || nm[ln - 1] != '=') return NULL;
  memcpy(buf, nm, ln - 1);
  buf[ln - 1] = 0;
  return buf;
}
/* ...does class cls define nm itself on side sg (a writer `nm=` as an
   attribute's too)? */
static int lr_own_is(const Compiler *c, int v, int cls, int side) {
  return v >= 0 ? v == 4 * cls + side : (-1 - v) % 4 == side && elab_header_class(c, (-1 - v) / 4, NULL, NULL) == cls;
}
static int lr_body_names_owns(const Compiler *c, const LrBodyNames *x, int cls, int sg, const char *nm) {
  char buf[256];
  const char *base = lr_writer_base(nm, buf, sizeof buf);
  for (int i = ani_first(&x->own, nm); i < x->own.n && sp_streq(x->own.e[i].name, nm); i++)
    if (lr_own_is(c, x->own.e[i].v, cls, 2 * sg)) return 1;
  for (int i = base ? ani_first(&x->own, base) : x->own.n; i < x->own.n && sp_streq(x->own.e[i].name, base); i++)
    if (lr_own_is(c, x->own.e[i].v, cls, 2 * sg + 1)) return 1;
  return 0;
}
/* ...is class-side name nm (a class method's) read by a reader that reads
   no class-side version's visibility cell: a list of an object's methods
   the cells do not answer (list_cells_shape), a respond_to? they do not
   answer (respond_to_cells_shape) or a Method maker that finds only public
   methods naming it, or a call or a send of it with a block, which binds no
   face entry? Such a reader answers from the table, whose visibility a
   class-side word's version does not change; so a word a body runs on the
   class side bars nm, which keeps the form it has where the record holds no
   body versions. The others read the cells: a call or a send on a constant,
   on self or on a boxed value takes the face entry, whose arms read them
   (ct_face_for, cplan_cmethod_arm), a respond_to?, a defined? (its
   respond_to?) and a class's own list the presence cells
   (cplan_cmethod_presence), and method, singleton_method and
   instance_method find the method whatever its visibility */
static int lr_cside_unfollowed(const LrBodyNames *x, const char *nm) {
  return nm && (x->lists || anh_has(&x->cread, nm));
}
/* ...the class method around node whose self a word or a def there acts
   on: a `def self.m` or `def K.m`, or a def in a `class << self` body,
   around the node with no class body, `class << x` of another object, or
   an eval block on a constant between; -1 for none (a class body's own
   code, an instance method's) */
static int lr_body_cmethod(const NodeTable *nt, const int *par, int n, int node) {
  int inst = -1;
  for (int v = node, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_or_mod_kind(k)) return -1;
    if (k == NK_SingletonClassNode) {
      if (nt_kind(nt, nt_ref(nt, p, "expression")) != NK_SelfNode) return -1;
      if (inst >= 0) return inst;
    }
    const char *bn = k == NK_BlockNode && par[p] >= 0 && par[p] < n && nt_kind(nt, par[p]) == NK_CallNode ? nt_str(nt, par[p], "name") : NULL;
    if (bn && (is_class_eval_family(bn) || is_instance_eval_family(bn)) && lr_leaf(nt, nt_ref(nt, par[p], "receiver"))) return -1;
    if (k == NK_DefNode && nt_ref(nt, p, "receiver") >= 0) return p;
    if (k == NK_DefNode && inst < 0) inst = p;
  }
  return -1;
}
/* ...may a class of the program's have as its superclass the class of the
   header around class method d (subs, subany, anon)? *dk: that header's
   path (lr_body_key) */
static int lr_body_header_subclassed(Compiler *c, LrBodyNames *x, int d, const char **dk) {
  const NodeTable *nt = c->nt;
  int h = x->par[d];
  while (h >= 0 && h < x->n && !nt_is_class_or_mod_kind(nt_kind(nt, h))) h = x->par[h];
  const char *k = lr_body_key(c, x, h, 0);
  if (dk) *dk = k;
  return x->anon || x->subany || (k ? anh_has(&x->subs, k) : x->subs.n > 0);
}
/* ...may class method d of class cls run with a self other than cls? Not
   where no class of the program may have the class of d's header as its
   superclass (subs, subany, anon); else where the tree does not fix that
   class (lr_body_key), or where some call of d is not on a constant or in
   a class body that is that class (a constant some other write may bind,
   one of a name two classes have: lr_body_ref_key), or is one
   lr_body_names_read cannot place (unsure, dyn). All are facts of the
   tree, so the walk's first ask answers as the finished record would. A
   word or a non-public def there acts on the class the call runs on,
   which the record does not place a version on, so it bars its names
   (dropped once a body's version is placed on each class a call of it
   runs on) */
static int lr_body_self_unsure(Compiler *c, LrBodyNames *x, int d, int cls) {
  const NodeTable *nt = c->nt;
  const char *dn = d >= 0 ? nt_str(nt, d, "name") : NULL, *dk = NULL;
  if (d < 0) return 0;
  if (cls < 0 || cls >= c->nclasses) return 1;
  if (!lr_body_header_subclassed(c, x, d, &dk)) return 0;
  if (!dk || !dn || x->dyn || anh_has(&x->unsure, dn)) return 1;
  for (int i = ani_first(&x->sites, dn); i < x->sites.n && sp_streq(x->sites.e[i].name, dn); i++) {
    int v = x->sites.e[i].v;
    const char *sk = nt_kind(nt, v) == NK_ClassNode ? lr_body_key(c, x, v, 0) : lr_body_ref_key(c, x, lr_leaf(nt, v), 0);
    if (!sk || !sp_streq(sk, dk)) return 1;
  }
  return 0;
}
/* ...is the definer call at node in the block of a define_singleton_method (the nearest block that is a definer's,
   with no def, class or module body between) whose class may have a subclass among the program's? The block runs
   with the class its method is called on as self, so a call on a subclass defines there: the same ask as for a
   class method's body (lr_body_self_unsure), which lr_body_cmethod does not find, the block being no def. The class
   is the receiver's (a constant's key, else the class body around the call); one the tree does not fix is unsure */
static int lr_body_dsm_unsure(Compiler *c, LrBodyNames *x, int node) {
  const NodeTable *nt = c->nt;
  for (int v = node, p; v >= 0 && v < x->n && (p = x->par[v]) >= 0 && p < x->n; v = p) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_mod_def_kind(k)) return 0;
    int call = k == NK_BlockNode ? x->par[p] : -1;
    if (call < 0 || call >= x->n || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != p) continue;
    const char *bn = nt_str(nt, call, "name");
    if (is_define_method_name(bn)) return 0;   /* (self there is an object) */
    if (!is_define_singleton_method_name(bn)) continue;
    int rv = nt_ref(nt, call, "receiver"), h = call;
    while (h >= 0 && h < x->n && !nt_is_class_or_mod_kind(nt_kind(nt, h))) h = x->par[h];
    const char *key = rv >= 0 && nt_kind(nt, rv) != NK_SelfNode ? lr_body_ref_key(c, x, lr_leaf(nt, rv), 0) : lr_body_key(c, x, h, 0);
    return x->anon || x->subany || (key ? anh_has(&x->subs, key) : x->subs.n > 0);
  }
  return 0;
}
/* ...does a body's word at node bar its names (lr_body_forms), keeping the
   unplaced form? In a program that defines method_missing, in a body that
   may reach code the record cannot follow (lr_body_followed), in a class
   method a call may run on a subclass (lr_body_self_unsure); and for a
   name the class does not define itself on that side (a version would be
   the word's from the start, where an inherited method's visibility holds
   until the word runs, and a name nothing defines has no method a reader
   may count: the word raises NameError where it runs,
   emit_vis_word_absent), or, on the class side, one a reader that reads no
   class-side version names (lr_cside_unfollowed); and for a method body's
   protected word, a name a call in a block whose self nothing tells calls
   (untold): the call plan takes the scope's self there, which a protected
   version would close where the block runs with an instance of the class;
   and for module_function, a name the module object has a builtin method of
   (Kernel's private puts): its copy's version would stand over a builtin's,
   as a class-method word's on one would */
static int lr_body_word_barred(Compiler *c, const int *par, int n, int node, LrBodyNames *x) {
  const NodeTable *nt = c->nt;
  int cls, sg;
  lr_word_side(c, par, n, node, -1, &cls, &sg);
  if (x->mm || !lr_body_followed(c, par, n, node) ||
      lr_body_self_unsure(c, x, lr_body_cmethod(nt, par, n, node), cls))
    return 1;
  int untold = lr_body_word(nt, node) == BVIS_PROTECTED && lr_body_def(nt, par, n, node) >= 0;
  int mf = lr_word_is_mf(nt, node), copies, reach = lr_word_reach(c, node, cls, sg, &copies, NULL);
  for (int k = 0; k < reach && lr_word_name(nt, node, k, 1); k++) {
    const char *nm = lr_word_name(nt, node, k, 1);
    if (!lr_body_names_owns(c, x, cls, sg, nm) || (sg && lr_cside_unfollowed(x, nm)) ||
        (untold && anh_has(&x->untold, nm)) ||
        (mf && cplan_class_builtin_has(c, cls, nm)))
      return 1;
  }
  return 0;
}
/* ...does a body's definer call at node (lr_body_call) bar its names, keeping the form they have where the record
   holds no body versions? Where the tree does not spell the class self is (lr_call_side reading no receiver: an
   instance method's self is an object), on a chain the record does not hold (lr_chain_open), on a module (an
   include, extend or prepend copy carries the module's def versions only), in a class method a call may run on a
   subclass (lr_body_self_unsure: the call defines on the class it runs on; so in a define_singleton_method's block,
   lr_body_dsm_unsure), for a definer the program's own method
   of its name may answer (an_user_method_reaches: Module's may never run), for a name that is not public where it
   runs (a section's word or a visibility word around it, lr_body_def_vis; initialize and its kin), and on the instance
   side where the program gives an object a singleton method or module (LrBodyNames.osg: the class the analysis
   makes of that object reads its class's methods from the start) */
static int lr_body_call_barred(Compiler *c, const int *par, int n, int node, LrBodyNames *x) {
  int cls, sg;
  char b[ELAB_FORM_NAME_CAP];
  lr_call_side(c, par, n, node, -1, &cls, &sg);
  if (cls < 0 || lr_chain_open(c, cls) || comp_class_is_module(c, &c->classes[cls]) ||
      an_user_method_reaches(c, nt_str(c->nt, node, "name"), 1) ||
      lr_body_self_unsure(c, x, lr_body_cmethod(c->nt, par, n, node), cls) || lr_body_dsm_unsure(c, x, node) ||
      lr_body_def_vis(c, par, n, node, sg) != BVIS_PUBLIC ||
      (!sg && x->osg))
    return 1;
  if (sg) return 0;   /* (before the memo, which is of a node's instance side) */
  LoadRecord *r = c->lrec;
  if (r->ipn_node != node + 1) {
    const char *cn;
    r->ipn_any = 0;
    for (int k = 0; !r->ipn_any && (cn = elab_call_form_name(c->nt, node, k, b, sizeof b, NULL)); k++)
      r->ipn_any = lr_kin_name(cn, sg);
    r->ipn_node = node + 1;
  }
  return r->ipn_any;
}
/* ...does every run of a body's definer call at node define on one class and side (the owner an environment of
   the definer's blocks belongs to)? Not where the tree spells no class self is (lr_call_side: an instance method's
   self is an object), on a chain the record does not hold, or in a class method or a define_singleton_method's block
   a call may run on a subclass (lr_body_self_unsure, lr_body_dsm_unsure: the call defines on the class it runs on) */
static int lr_body_owner_fixed(Compiler *c, const int *par, int n, int node, LrBodyNames *x) {
  int cls, sg;
  lr_call_side(c, par, n, node, -1, &cls, &sg);
  return cls >= 0 && !lr_chain_open(c, cls) && !lr_body_self_unsure(c, x, lr_body_cmethod(c->nt, par, n, node), cls) &&
         !lr_body_dsm_unsure(c, x, node);
}
/* ...does a body's non-public def at node d bar its name (lr_body_forms)? In a body that may reach code the record
   cannot follow (lr_body_followed), in a class method a call may run on a subclass, which the word the def's value is
   given to acts on (lr_body_self_unsure), for a class method's def a reader that reads no class-side version
   names (lr_cside_unfollowed), and for a protected instance method's def a call in a block whose self nothing tells
   (untold, as for a protected word) */
static int lr_body_def_barred(Compiler *c, const int *par, int n, int d, LrBodyNames *x) {
  const NodeTable *nt = c->nt;
  int fs, dr = nt_ref(nt, d, "receiver"), cls = lr_body_frame(c, par, n, d, -1, 1, &fs, NULL);
  int cside = (dr >= 0 && nt_kind(nt, dr) == NK_SelfNode) || fs == LR_FS_SCLASS || fs == LR_FS_IEVAL_SCLASS;
  return !lr_body_followed(c, par, n, d) || (cside && lr_cside_unfollowed(x, nt_str(nt, d, "name"))) ||
         lr_body_self_unsure(c, x, lr_body_cmethod(nt, par, n, d), cls) ||
         (dr < 0 && lr_body_def(nt, par, n, d) >= 0 && lr_body_def_vis(c, par, n, d, 0) == BVIS_PROTECTED && anh_has(&x->untold, nt_str(nt, d, "name")));
}
/* ...does the entry candidate at node id bar its names: each a version of the body it runs in but for its bars
   (lr_body_forms)? A bar that reads the class of a header the walk has not opened yet as not recorded names that
   header (lr_bform_miss), where the entry is asked again once it opens (lr_bform_live) */
static int lr_bform_bars(Compiler *c, const int *par, int n, int id, LrBodyNames *x) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  /* (a body's word is a version, lr_body_def_version, where the tree spells the class self is, lr_body_word_frame;
     a placed one still bars: its version's visibility the plan answers from where the word runs, ahead of the
     readers before it, lr_version_vis) */
  if (k == NK_CallNode && lr_body_word(nt, id) && lr_body_around(nt, par, n, id) >= 0 && lr_body_word_frame(c, par, n, id) &&
      !lr_body_word_barred(c, par, n, id, x))
    return 0;
  /* (so is a body's definer call, lr_body_call, but a barred one) */
  if (lr_body_call(c, id) >= 0 && lr_body_around(nt, par, n, id) >= 0 && !lr_body_call_barred(c, par, n, id, x)) return 0;
  if (k != NK_DefNode) return 1;
  int dr = nt_ref(nt, id, "receiver");
  /* (a `def m` that lands on main is a version of main's history as a class's def is of its class's: the plan
     answers main's versions, a body's among them, as Object's; a `def self.m` there is main's singleton's, which
     still bars) */
  return lr_kin_name(nt_str(nt, id, "name"), dr >= 0) ||
         (dr >= 0 && nt_kind(nt, dr) == NK_SelfNode && !nt_int(nt, id, "kernel_def", 0) && lr_frame_main(nt, par, n, id)) ||
         (lr_body_around(nt, par, n, id) >= 0 && !lr_body_def_public(c, par, n, id, dr >= 0) && lr_body_def_barred(c, par, n, id, x));
}
static void lr_body_forms(Compiler *c, const int *par, int n) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  if (r->walk ? r->bform_n != 0 : r->bform_n == n + 1) return;
  int cap = 0, nold = r->bform_n < 0 ? r->nbform : 0, nal = 0, cal = 0, *al = NULL;   /* al: the top level's aliases, by node */
  struct LrBodyForm *old = nold ? r->bform : NULL;
  if (!old) free(r->bform);
  r->bform = NULL; r->nbform = 0;
  free(r->bown);
  r->bown = sp_xcalloc((size_t)n + 1, 1);
  r->nbown = n;
  LrBodyNames x;   /* (the tree's names the bars ask, lr_body_word_barred; the walk's kept for lr_bform_live) */
  lr_body_names_read(c, par, n, &x);
  if (r->bnames) { lr_body_names_free(r->bnames); free(r->bnames); r->bnames = NULL; }
  for (int id = 0; id < n; id++) {
    NodeKind k = nt_kind(nt, id);
    /* (a literal send names the entry it makes, `send(:define_method, :m)`; used, the arguments the sends take.
       Spinel makes no method of one, so it bars the name: a body's version would hide the method CRuby has. A
       send of a visibility word is the word (vis_word_call); one that raises, `public_send(:private, :m)`, is none) */
    int used = 0;
    const char *nm = k == NK_CallNode ? call_sent_name(nt, id, &used) : NULL;
    int recv = k == NK_CallNode ? nt_ref(nt, id, "receiver") : -1, vis = nm && (visibility_of_name(nm) || class_method_vis_of_name(nm));
    if (used && vis && !vis_word_call(nt, id, NULL)) continue;
    if (k == NK_CallNode && (!nm || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) || !(vis || is_method_naming_call(nm)))) continue;
    if (k == NK_CallNode && lr_body_call(c, id) >= 0 && lr_body_around(nt, par, n, id) >= 0)
      r->bown[id] = lr_body_owner_fixed(c, par, n, id, &x);
    r->bform_pend = -1;
    int bars = lr_bform_bars(c, par, n, id, &x), hdr = r->bform_pend;
    if (!bars || (k != NK_DefNode && k != NK_AliasMethodNode && k != NK_UndefNode && k != NK_CallNode)) continue;
    if (k == NK_DefNode) {
      lr_bform_add(r, &cap, nt_str(nt, id, "name"), id, 0, hdr, NULL);
      continue;
    }
    int main = (k == NK_AliasMethodNode || k == NK_UndefNode) && lr_frame_main(nt, par, n, id);
    /* (the top level's other entries are versions at their points, where public; not a send's) */
    if (!vis && !main && !used && lr_body_around(nt, par, n, id) < 0 && lr_body_def_public(c, par, n, id, 1)) {
      if (k == NK_AliasMethodNode || (nm && is_alias_method_name(nm))) {
        if (nal == cal) al = sp_xrealloc(al, sizeof *al * (size_t)(cal = cal ? 2 * cal : 16));
        al[nal++] = id;
      }
      continue;
    }
    if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      lr_bform_add(r, &cap, nn >= 0 ? vis_arg_name(nt, nn) : NULL, id, 0, hdr, NULL);
      continue;
    }
    int m = 0, an = k == NK_CallNode ? nt_ref(nt, id, "arguments") : -1;
    const int *v = k == NK_UndefNode ? nt_arr(nt, id, "names", &m) : an >= 0 ? nt_arr(nt, an, "arguments", &m) : NULL;
    int skip = used < m ? used : m;
    if (v) v += skip, m -= skip;
    /* (alias_method, define_method: the first names the method) */
    if (nm && !is_method_list_call(nm) && !vis && m > 1) m = 1;
    /* (a visibility word's names, an Array's elements among them, as the bars read them: lr_word_name) */
    int wd = k == NK_CallNode && lr_body_word(nt, id) && lr_body_around(nt, par, n, id) >= 0;   /* (a barred body word: its defs' names too) */
    /* (an instance word placed in a class body is an entry of its name's history with a point of its own, which the plan
       orders before a body's version of the name: it bars none; a class-method word keeps barring, as the class side's
       faces read it) */
    int placedw = k == NK_CallNode && lr_body_word(nt, id) && lr_body_around(nt, par, n, id) < 0 && !lr_body_word_cside(nt, id);
    for (int a = 0; vis && !placedw && lr_word_name(nt, id, a, wd); a++) lr_bform_add(r, &cap, lr_word_name(nt, id, a, wd), id, 0, hdr, NULL);
    for (int a = 0; !vis && v && a < m; a++) lr_bform_add(r, &cap, vis_arg_name(nt, v[a]), id, nm && is_attr_name(nm), hdr, NULL);
  }
  if (r->nbform) qsort(r->bform, (size_t)r->nbform, sizeof *r->bform, lr_bform_cmp);
  /* (an alias at the top level of a name the index holds, until none is new) */
  for (int more = nal > 0; more; ) {
    more = 0;
    for (int i = 0; i < nal; i++) {
      int id = al[i], nn, on, m = 0;
      if (id < 0) continue;
      if (nt_kind(nt, id) == NK_AliasMethodNode) { nn = nt_ref(nt, id, "new_name"); on = nt_ref(nt, id, "old_name"); }
      else {
        int an = nt_ref(nt, id, "arguments");
        const int *v = an >= 0 ? nt_arr(nt, an, "arguments", &m) : NULL;
        nn = m > 1 ? v[0] : -1; on = m > 1 ? v[1] : -1;
      }
      const char *nw = nn >= 0 ? vis_arg_name(nt, nn) : NULL, *og = on >= 0 ? vis_arg_name(nt, on) : NULL;
      if (!nw || !lr_bform_has(r, og) || lr_bform_has(r, nw)) continue;
      lr_bform_add(r, &cap, nw, id, 0, -1, og);   /* (one while og has one, lr_bform_live) */
      qsort(r->bform, (size_t)r->nbform, sizeof *r->bform, lr_bform_cmp);
      al[i] = -1;
      more = 1;
    }
  }
  free(al);
  if (r->walk && (r->bnames = malloc(sizeof *r->bnames))) *r->bnames = x;
  else lr_body_names_free(&x);
  if (old) { lr_bform_check(old, nold, r); free(old); }
  r->bform_n = r->walk ? -(n + 1) : n + 1;
}

/* Can def node d, which a body around it makes, be a version of the
   history it writes? The call plan answers no entry of a body but a def
   or a visibility word with names as a body's version yet, and once a name has versions its readers
   read every history of the name as versions only: the record's by-name
   index (lr_vers, LrVers) chains the name's histories across the classes
   and both sides, and the plan asks of it by name (elab_method_versions,
   elab_method_late, elab_method_replaced: an entry's arms, the poly arms,
   the presence readers, respond_to?, method_defined? and the list readers,
   the hooks), skipping the entries that are no version (lr_is_version).
   So the def is one of any visibility but initialize and its kin
   (lr_kin_name), whose version holds the visibility it has where it
   runs (lr_body_def_vis), and the program holds no entry of the name the plan cannot answer next to it
   (lr_body_forms), in any class, on either side, in a body or at the top
   level. Otherwise every entry bodies make of the name keeps the form it
   has where the record holds no body versions: unplaced in a class body,
   a definition the record cannot follow in a method body. */
static int lr_body_name_free(Compiler *c, const int *par, int n, const char *name, int own);
static int lr_body_def_version(Compiler *c, const int *par, int n, int d, int sg) {
  const NodeTable *nt = c->nt;
  /* (a visibility word, lr_body_word: a version where no name it takes is barred, and where each def it takes,
     whose own version holds the visibility, is one: a barred def keeps the word in the form it has where the
     record holds no body versions too, `private def m` as a definition the record cannot follow) */
  /* (a definer call, lr_body_call: a version where no name it defines is barred; its own bars, lr_body_call_barred,
     among them) */
  char b[ELAB_FORM_NAME_CAP];
  const char *cn;
  int definer = lr_body_call(c, d) >= 0;   /* (once: it reads every name the call takes) */
  for (int k = 0; definer && (cn = elab_call_form_name(nt, d, k, b, sizeof b, NULL)); k++)
    if (!lr_body_name_free(c, par, n, cn, -1)) return 0;
  if (definer) return 1;
  if (nt_kind(nt, d) == NK_CallNode) {
    if (!lr_body_word(nt, d)) return 0;
    /* (a module_function's names as far as it reaches, lr_word_reach: the ones past it it never changes) */
    int cls, wsg, copies;
    lr_word_side(c, par, n, d, -1, &cls, &wsg);
    int reach = lr_word_reach(c, d, cls, wsg, &copies, NULL);
    for (int k = 0; k < reach && lr_word_name(nt, d, k, 1); k++) if (!lr_body_name_free(c, par, n, lr_word_name(nt, d, k, 1), -1)) return 0;
    int ac; const int *av = nt_call_args(nt, d, &ac);
    for (int i = 0; i < ac; i++) if (nt_kind(nt, av[i]) == NK_DefNode && !lr_body_def_version(c, par, n, av[i], sg)) return 0;
    return 1;
  }
  const char *name = nt_str(nt, d, "name");
  int a = d < n ? par[d] : -1, w = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1;
  return name && !lr_kin_name(name, sg) && lr_body_name_free(c, par, n, name, w);
}
/* ...is name one the program makes no entry of that bars a body's version
   of it (lr_body_forms), but node own's (a def's word: a barred
   class-method word bars the defs it takes as its own names, not their
   versions)? */
static int lr_body_name_free_at(Compiler *c, const int *par, int n, const char *name, int own, int depth);
/* ...does entry f still bar: asked again, and kept, once the header whose class its bar read as not recorded
   (f->hdr) has opened, as that class's own entries are asked only then (lr_body_target); a top-level alias's (via)
   while its old name has one */
/* ...is node a module_function whose reach (lr_word_reach) stops short of the names it takes, at a method no module
   the record holds yet has (elab_module_has_method)? */
static int lr_word_reach_short(Compiler *c, const int *par, int n, int node) {
  const NodeTable *nt = c->nt;
  int cls, sg, copies, names = 0;
  if (nt_kind(nt, node) != NK_CallNode || !lr_body_word(nt, node) || !lr_word_reach_limits(nt, node)) return 0;
  lr_word_side(c, par, n, node, -1, &cls, &sg);
  int reach = lr_word_reach(c, node, cls, sg, &copies, NULL);
  names = elab_word_elems(nt, node);   /* (counted as the reach counts: a def is one element, an Array given alone has its elements in place) */
  return reach >= 0 && reach < names;
}
static int lr_bform_live(Compiler *c, const int *par, int n, struct LrBodyForm *f, int depth) {
  LoadRecord *r = c->lrec;
  if (f->gone) return 0;
  if (f->via) return depth > 16 || !lr_body_name_free_at(c, par, n, f->via, -1, depth + 1);
  if (f->hdr < 0 || !r->bnames || elab_header_class(c, f->hdr, NULL, NULL) == LR_UNKNOWN_CLASS) return 1;
  r->bnames->par = par;   /* (the map the names were read with may have been replaced since: nt_parents frees it) */
  r->bform_pend = -1;
  int bars = lr_bform_bars(c, par, n, f->node, r->bnames);
  /* (a module_function whose reach stops short of its names stops at one no method the record holds yet has: an
     include it has not recorded yet may give it one, so the word stays barred, as at the finished record) */
  if (!bars && lr_word_reach_short(c, par, n, f->node)) {
    f->hdr = -1;
    return 1;
  }
  f->gone = !bars;
  f->hdr = f->gone ? -1 : r->bform_pend;
  return !f->gone;
}
static int lr_body_name_free(Compiler *c, const int *par, int n, const char *name, int own) {
  return lr_body_name_free_at(c, par, n, name, own, 0);
}
static int lr_body_name_free_at(Compiler *c, const int *par, int n, const char *name, int own, int depth) {
  LoadRecord *r = c->lrec;
  lr_body_forms(c, par, n);
  size_t ln = strlen(name);
  for (struct LrBodyForm *f = (struct LrBodyForm *)lr_bform_first(r, name, ln); f && f < r->bform + r->nbform && sp_streq(f->name, name); f++)
    if ((f->node != own || own < 0) && lr_bform_live(c, par, n, f, depth)) return 0;
  /* (an accessor's writer: its reader's name with =) */
  for (struct LrBodyForm *f = ln > 1 && name[ln - 1] == '=' ? (struct LrBodyForm *)lr_bform_first(r, name, ln - 1) : NULL;
       f && f < r->bform + r->nbform && !strncmp(f->name, name, ln - 1) && !f->name[ln - 1]; f++)
    if (f->attr && lr_bform_live(c, par, n, f, depth)) return 0;
  return 1;
}

/* Does the record hold def node `def` (or a visibility word, lr_body_word),
   with no point, as a version of the body it runs in (lr_body_versions):
   one it knows the target of
   (lr_body_target), public where it runs, of a name the program makes no
   entry of that bars it (lr_body_def_version)? Its version opens where the
   body first runs, so the def is no definition the record cannot follow
   (lr_node_defines). Asked first
   while the walk records, where a class it has not reached yet answers no,
   and kept (LR_KEY_HELD): a yes is then the answer of the whole record, and
   a def it does not hold, which lr_body_versions may still record, counts
   as a definition the record cannot follow, so the calls that run its body
   stay opaque. SPINEL_ELAB_CHECK asks it again of the finished record
   (lr_check_held). */
static int lr_body_holds(Compiler *c, int def) {
  LoadRecord *r = c->lrec;
  const int *par = lr_par(c, 1);   /* (the walk's: the tree's) */
  int cls, sg;
  return def < r->n && r->at[def] >= 0 && (r->bits[def] & LR_LATE) && lr_body_around(c->nt, par, r->n, def) >= 0 &&
         lr_body_target(c, par, r->n, def, 1, &cls, &sg) && lr_body_def_version(c, par, r->n, def, sg);
}
/* ...its first answer, kept */
static int lr_body_held(Compiler *c, int def) {
  const LrHist *h = lr_hist(c->lrec, LR_KEY_HELD, def, "", 0);
  if (h && h->n) return h->v[h->n - 1].vis;
  int held = lr_body_holds(c, def);
  lr_version(c->lrec, LR_KEY_HELD, def, "", (LrDef){ def, LR_OPAQUE, (unsigned char)held, 0, 0, NULL });
  return held;
}

/* ...does class-method word id, which takes literal names only, name first one no method or accessor of the
   program's has on either side and no class or module answers as a builtin's (the word on class cls)? It raises
   NameError where it runs, ahead of every name (emit_vis_word_absent), and changes nothing */
static int lr_cside_word_absent(Compiler *c, int id, int cls) {
  const NodeTable *nt = c->nt;
  const char *nm = lr_word_name(nt, id, 0, 0);
  int nd = 0, nl = 0;
  while (lr_word_name(nt, id, nd, 1)) nd++;
  while (lr_word_name(nt, id, nl, 0)) nl++;
  return nm && nd == nl && cls >= 0 && cls < c->nclasses && !an_user_defines_method(c, nm) &&
         !comp_name_answered_any_side(c, nm) && !cplan_class_builtin_has(c, cls, nm);
}
/* (asked of the tree, as lr_body_holds asks its target: a word the record keeps unplaced runs on that class too,
   and answers its names. One that takes a def answers only as the def's version, the record's kept answer,
   which lr_unplaced_words asks of every body word a late body holds: unplaced, it keeps the form that refuses
   it. Neither ask adds a history, so one a reader holds stays where it is) */
/* See analyze.h. */
/* ...the `class << x` header whose body is the nearest frame around node (no class or module body, method, or
   eval block between), else -1 */
static int lr_sclass_around(const NodeTable *nt, const int *par, int n, int node) {
  for (int v = node, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_SingletonClassNode && nt_ref(nt, p, "body") == v) return p;
    if (((nt_is_class_or_mod_kind(k)) && nt_ref(nt, p, "body") == v) || k == NK_DefNode ||
        (k == NK_BlockNode && par[p] >= 0 && nt_ref(nt, par[p], "block") == p && elab_opens_frame(nt, par[p])))
      return -1;
  }
  return -1;
}
/* See analyze.h. A `class << self` body inside another `class << x` body has the outer one's singleton as its
   self: a level each, then the outer one's self as lr_word_side reads it */
int elab_word_singleton(Compiler *c, int id, int *levels) {
  LoadRecord *r = c->lrec;
  const int *par = !r || !r->recorded || id < 0 || id >= r->n ? NULL : lr_par(c, 1);
  int cls, sg, v = id, p, lv = 0;
  *levels = 0;
  if (!par) return -1;
  while ((p = lr_sclass_around(c->nt, par, r->n, v)) >= 0 && nt_kind(c->nt, nt_ref(c->nt, p, "expression")) == NK_SelfNode &&
         lr_sclass_around(c->nt, par, r->n, p) >= 0)
    lv++, v = p;
  lr_word_side(c, par, r->n, v, -1, &cls, &sg);
  if (!sg || cls < 0 || cls >= c->nclasses) return -1;
  *levels = lv + 1;
  return cls;
}
int elab_body_word(Compiler *c, int id, int *cls) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const int *par = !r || !r->recorded ? NULL : lr_par(c, 1);
  int sg, an = 0, ad = 0;
  *cls = LR_UNKNOWN_CLASS;
  if (!par || id >= r->n || !lr_body_word(nt, id) || lr_body_around(nt, par, r->n, id) < 0 ||
      !lr_body_target(c, par, r->n, id, 0, cls, &sg) || *cls < 0)
    return 0;
  /* (a class-method word is one only as its version: the record keeps no unplaced form of it, whose names a barred
     one would leave as the table has them, where CRuby changes them; or as one that raises NameError where it runs
     and changes nothing, lr_cside_word_absent) */
  if (lr_body_word_cside(nt, id)) {
    const LrHist *wh = lr_word_name(nt, id, 0, 1) ? lr_hist(r, *cls, 1, lr_word_name(nt, id, 0, 1), 0) : NULL;
    int have = 0;
    for (int j = 0; wh && j < wh->n && !have; j++) have = wh->v[j].node == id && wh->v[j].body;
    if (!have && lr_word_name(nt, id, 0, 1) && !lr_cside_word_absent(c, id, *cls)) return 0;
  }
  const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; i < an; i++) ad |= nt_kind(nt, av[i]) == NK_DefNode;
  const LrHist *h = ad ? lr_hist(r, LR_KEY_HELD, id, "", 0) : NULL;
  return !ad || (h && h->n && h->v[h->n - 1].vis);
}

/* The larger of two answers of what code may do (LR_OPAQUE_*) */
static int lr_most(int o, int w) {
  return w > o ? w : o;
}

/* What may a call of `name` in a method body do, by the methods of the
   program's it may run: 0 nothing, else the most any of them may
   (LR_OPAQUE_*)? The most of what each place the program defines the name
   may do (lr_body_defines), and define, where a def is not recorded yet
   (past the frontier, or in a method body, while the record is made, but
   one it holds as a body's version, lr_body_held), or
   the place is an attr, an alias or a define_method. A name the program
   defines nowhere is a builtin's, which lr_node_defines answers for by its
   name. */
static int lr_node_defines(Compiler *c, int n, int direct, int depth);
/* What may a method a define_method of a computed name defines do, run
   (LoadRecord.anon_blocks): the most any of their blocks may, as
   lr_node_defines answers for its parameters and body. Any name may be
   one's, so a call of any name may run one, a call in such a block too.
   That cycle is asked as a guess, nothing first: an answer equal to the
   guess holds of the cycle, at or above the least it can hold, and is
   kept; another is asked again with it for the guess, every memo answer
   stored while it was asked taken back, as one that may rest on the guess
   (lr_journal_drop). Kept once asked, but while the record watches a
   name, whose asks differ, or while a def's cycle it may rest on is
   asked. */
/* The memo answers journaled since jr0 taken back, as ones that may rest
   on a guess that did not hold, with the memos kept outside the histories
   that may rest on them too */
static void lr_journal_drop(LoadRecord *r, int jr0) {
  for (int i = r->nanon_jr - 1; i >= jr0; i--) {
    LrHist *h = lr_hist(r, r->anon_jr[i].a, r->anon_jr[i].b, r->anon_jr[i].name, 0);
    if (h && h->n) { free((char *)h->v[h->n - 1].target); h->n--; }
  }
  r->nanon_jr = jr0;
  memset(r->anon_at, 0, sizeof r->anon_at);
  r->callbacks = 0;
}
static int lr_anon_defines(Compiler *c, int direct, int depth) {
  LoadRecord *r = c->lrec;
  int d = direct == LR_DEFINES_TREE ? 2 : direct != 0;
  if (!r->nanon) return 0;
  if (r->anon_busy) return r->anon_guess;   /* (the cycle: see above) */
  if (r->anon_at[d] && !r->watch) return r->anon_at[d] - 1;
  if (depth > LR_DEFINES_DEPTH) return LR_OPAQUE_DEFINES;
  int jr0 = r->nanon_jr, o = 0;
  for (int guess = 0;; guess = o) {
    r->anon_busy = 1;
    r->anon_guess = (unsigned char)guess;
    o = 0;
    for (int i = 0; i < r->nanon && o != LR_OPAQUE_DEFINES; i++)
      o = lr_most(o, lr_node_defines(c, r->anon_blocks[i], direct, depth + 1));
    r->anon_busy = 0;
    if (o == guess) break;
    lr_journal_drop(r, jr0);
    if (o == LR_OPAQUE_DEFINES) break;   /* (the most there is, whatever the guess) */
  }
  /* (an answer a def's guess may hold up stays journaled for that def) */
  if (!r->ndask) r->nanon_jr = jr0;
  if (!r->watch && !r->ndask) r->anon_at[d] = (unsigned char)(o + 1);
  return o;
}

/* May a builtin method `name` run a block the program handed a builtin
   object before (an Enumerator's, a Thread's or Fiber's, a Proc, a Hash's
   default proc)? Such a call runs program code no method of the name
   holds, which the record does not follow: the Enumerator's and
   Enumerable's own methods (Enumerator::Lazy's force and eager besides),
   and those of the others that run it. */
static int lr_name_runs_stored_block(const char *name) {
  static const char *const runs[] = {
    "value", "join", "resume", "transfer", "call", "()", "yield", "[]", "===", "to_proc", "dig", "default", "values_at",
    "fetch_values", "force", "eager" };
  for (size_t i = 0; i < sizeof runs / sizeof *runs; i++) if (sp_streq(name, runs[i])) return 1;
  return core_method_vis("Enumerator", name, 0, NULL) > 0 || core_method_vis("Enumerable", name, 0, NULL) > 0;
}

static int lr_body_defines_as(Compiler *c, int def, int direct, int depth, const char *key);
static int lr_alias_copies_program(Compiler *c, int an, const char *made, const char *old);

/* Is def node `def`, at point p, one the walk has not reached (no point
   yet, or one past the frontier) at the top of the load: a statement of a
   file's top level or of a class or module body, those bodies nested only
   in statements of the same kind up to the file (no method body, block,
   conditional, begin, `class << x` or call around it)? */
static int lr_def_ahead(Compiler *c, int def, LoadPoint p) {
  LoadRecord *r = c->lrec;
  const int *par = lr_par(c, 1);
  if (!par || def >= r->n || nt_kind(c->nt, def) != NK_DefNode || !(p.region < 0 || p.seq >= r->frontier)) return 0;
  int up = par[def];
  if (up < 0 || nt_kind(c->nt, up) != NK_StatementsNode) return 0;
  for (; up >= 0; up = up < r->n ? par[up] : -1) {
    NodeKind k = nt_kind(c->nt, up);
    if (k == NK_ProgramNode) return 1;
    if (k != NK_StatementsNode && k != NK_ClassNode && k != NK_ModuleNode) return 0;
  }
  return 0;
}

static int lr_callee_defines(Compiler *c, const char *name, int direct, int depth) {
  LoadRecord *r = c->lrec;
  int o = 0;
  if (r->names_any) return LR_OPAQUE_DEFINES;
  /* (a method a computed define_method makes may be the call's) */
  if (r->nanon && (o = lr_anon_defines(c, direct, depth)) == LR_OPAQUE_DEFINES) return o;
  /* The name, and the old name of each alias that makes one of them: an
     alias copies the method the old name finds when it runs, so a call of
     the new name may run a method of the old name's (a def's, an attr
     form's, another alias's), or one of the name the program makes
     otherwise, or a builtin of the name (below). One whose old name the
     program does not make, or a core class's method has, may copy a
     builtin method, which may run anything (`alias_method :s, :send`),
     but where every alias that adds it copies the program's method of it
     (lr_alias_copies_program: core[k] stays 0) */
  const char *ns[32];
  unsigned char core[32] = { 0 };
  int nns = 0;
  ns[nns++] = name;
  for (int k = 0; k < nns; k++) {
    const char *nm = ns[k];
    int nn = 0, nd = 0, na = 0, nl = 0;
    lr_name_range(r->names, r->nnames, sizeof *r->names, nm, &nn);
    const LrSite *d = lr_name_range(r->defs, r->ndefs, sizeof *r->defs, nm, &nd);
    const LrSite *al = lr_name_range(r->als, r->nals, sizeof *r->als, nm, &nl);
    lr_name_range(r->accs, r->naccs, sizeof *r->accs, nm, &na);
    if (k > 0 && (!nn || (core[k] && core_method_name_any(nm)) || is_load_effect_call(nm))) return LR_OPAQUE_DEFINES;
    /* (a method made another way than by a def, an attr form or an alias
       of a name the source spells, a define_method's, may run anything) */
    if (nd + na + nl < nn) return LR_OPAQUE_DEFINES;
    /* (an attr form's reader reads an instance variable and calls nothing;
       its writer writes one. Wherever the form is, and whether or not the
       walk has reached it: a call before it runs another method of the
       name, one the names hold too, or what the runtime calls back for a
       name nothing answers (method_missing, lr_callbacks_define). An attr
       form that runs a program's own method of its name makes no reader
       itself: what that method makes, it makes by a form the names take as
       well. But a builtin of the called name may run a block the program
       stored, and a receiver the record does not know may be one: such a
       name made by an attr form or an alias may define, as it did before
       those were read. The closure grows from the called name by its
       aliases only, so the first round asks it) */
    if (k == 0 && (na || nl) && lr_name_runs_stored_block(name)) return LR_OPAQUE_DEFINES;
    if (na && nm[strlen(nm) - 1] == '=') o = lr_most(o, LR_OPAQUE_WRITES);
    for (int i = 0; i < nl; i++) {
      const char *old = lr_alias_old(c->nt, al[i].node);
      int seen = -1, mine = old && core_method_name_any(old) && !lr_alias_copies_program(c, al[i].node, nm, old);
      for (int q = 0; q < nns && seen < 0; q++) if (sp_streq(ns[q], old)) seen = q;
      if (seen >= 0) {   /* (asked already, as copying no builtin: it may) */
        if (mine && seen > 0 && seen <= k) return LR_OPAQUE_DEFINES;
        if (mine && seen > 0) core[seen] = 1;
        continue;
      }
      if (nns == (int)(sizeof ns / sizeof *ns)) return LR_OPAQUE_DEFINES;
      core[nns] = (unsigned char)mine;
      ns[nns++] = old;
    }
    for (int i = 0; i < nd; i++) {
      LoadPoint p = elab_point_of(c, d[i].node);
      /* (a def the record holds as a body's version is followed: its body
         says, lr_body_held; asked unkept first, as a no of a class the walk
         has not reached yet would be kept) */
      int tree = direct == LR_DEFINES_TREE,
          held = !tree && !r->recorded && p.region < 0 && nt_kind(c->nt, d[i].node) == NK_DefNode && lr_body_holds(c, d[i].node) && lr_body_held(c, d[i].node);
      /* (one the walk has not reached, at the top of the load, is
         answered by its body, as a reached def is: a call before it runs
         another method of the name, which the names hold too, so its body
         only adds to the answer. That answer is kept apart from the one
         asked once the walk has reached it) */
      if (!tree && !r->recorded && !held && !r->watch && lr_def_ahead(c, d[i].node, p))
        o = lr_most(o, lr_body_defines_as(c, d[i].node, direct, depth + 1, direct ? "ahead-direct" : "ahead"));
      else if (!tree && !r->recorded && (p.region < 0 ? !held : p.seq >= r->frontier))
        return LR_OPAQUE_DEFINES;
      else o = lr_most(o, lr_body_defines(c, d[i].node, direct, depth + 1));
      if (o == LR_OPAQUE_DEFINES) return o;
    }
  }
  return o;
}

/* May node n call into the runtime, which may call back a method of the
   program's by itself (lr_callbacks_define): any call, and any node but
   those that only hold, read or write values. EL2a-2b's lr_node_runs
   draws the same line (its LR_DISPATCH); whichever lands second keeps
   one. */
static int lr_node_dispatches(const NodeTable *nt, int n) {
  switch (nt_kind(nt, n)) {
    case NK_ProgramNode: case NK_StatementsNode: case NK_BlockNode: case NK_ConstantReadNode: case NK_ConstantPathNode:
    case NK_SelfNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode:
    case NK_StringNode: case NK_SymbolNode: case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode:
    case NK_ParenthesesNode: case NK_BeginNode: case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: case NK_WhileNode:
    case NK_UntilNode: case NK_AndNode: case NK_OrNode: case NK_ReturnNode: case NK_BreakNode: case NK_NextNode:
    case NK_ArgumentsNode: case NK_BlockParametersNode: case NK_ParametersNode: case NK_RequiredParameterNode:
    case NK_OptionalParameterNode: case NK_LocalVariableReadNode: case NK_LocalVariableWriteNode:
    case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
    case NK_InstanceVariableWriteNode: case NK_ClassVariableWriteNode: case NK_InstanceVariableOrWriteNode:
    case NK_InstanceVariableAndWriteNode: case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode:
      return 0;
    default: return 1;
  }
}

/* Is k a write of a class variable or an instance variable? Neither calls
   back into the program (a global's setter may: $stdout= asks the value
   respond_to?, $0= asks it to_str). */
static int lr_variable_write(NodeKind k) {
  switch (k) {
    case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
    case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableTargetNode:
    case NK_ClassVariableWriteNode: case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode:
    case NK_ClassVariableOperatorWriteNode: case NK_ClassVariableTargetNode:
      return 1;
    default: return 0;
  }
}

/* Is call n `Marshal.load(s)` (`::Marshal`; `Marshal.restore` is one by
   then), the builtin module's, which loads no file? Its `load` is
   Marshal's own singleton method, found before Kernel#load. What it runs
   of the program's is a `load` the program makes for Marshal (in its
   singleton, a module it extends, ...) and what CRuby's loader calls back:
   a class's `_load`, an object's `marshal_load`, the argument's `to_str`
   (Spinel's own loader calls back none but to_str, but the record answers
   for CRuby's), and a const_missing where `Marshal` is read; lr_call_defines
   asks those (with `plain`) in place of the load effect. Only where the constant is
   the builtin's: no source writes or opens a `Marshal` anywhere (a nested
   one is found first from its scope), and nothing may write one by a name
   it does not spell: a const_set of such a name, a send of a name it
   computes with the two arguments a const_set takes, or an eval of a
   String. Only one plain argument: a proc as the second runs on each
   object loaded */
static int lr_marshal_load(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int used = 0, ac = 0;
  const char *sent = call_sent_name(nt, n, &used), *nm = nt_str(nt, n, "name");
  if (!sent || sent != nm || !is_load_name(nm) || nt_ref(nt, n, "block") >= 0) return 0;
  int rv = nt_ref(nt, n, "receiver");
  NodeKind rk = rv >= 0 ? nt_kind(nt, rv) : NK_NONE;
  if (!(rk == NK_ConstantReadNode || (rk == NK_ConstantPathNode && nt_ref(nt, rv, "parent") < 0)) ||
      !sp_streq(nt_str(nt, rv, "name"), "Marshal"))
    return 0;
  const int *av = call_args(nt, n, &ac);
  if (ac != 1) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode || ak == NK_ForwardingArgumentsNode) return 0;
  LoadRecord *r = c->lrec;
  if (!r->marshal_builtin) {
    int ok = !elab_source_writes_const(c, "Marshal", 0), cn = 0;
    const int *cv = nt_nodes_of_kind(nt, NK_CallNode, &cn);
    for (int i = 0; ok && i < cn; i++) {
      int u = 0, an = 0;
      const char *m = call_sent_name(nt, cv[i], &u);
      const int *xv = call_args(nt, cv[i], &an);
      if (!m) {
        ok = an - u < 2;
        /* (a splat or `...` may pass any number) */
        for (int j = u; ok && j < an; j++)
          ok = nt_kind(nt, xv[j]) != NK_SplatNode && nt_kind(nt, xv[j]) != NK_ForwardingArgumentsNode;
      }
      else if (is_const_set_name(m)) {
        const char *k = an > u ? vis_arg_name(nt, xv[u]) : NULL;
        ok = k && !sp_streq(k, "Marshal");
      } else ok = !(is_code_eval_name(m) && an > 0);
    }
    r->marshal_builtin = (unsigned char)(ok ? 1 : 2);
  }
  return r->marshal_builtin == 1;
}

/* What may a call of `nm` do, as lr_node_defines asks for a CallNode's: what
   the program's methods of that name may do, a call of `new` its initialize
   too; a load effect, or a name the record cannot read, may define.
   `plain`: the call is known to be no load effect (lr_marshal_load) */
static int lr_call_defines(Compiler *c, const char *nm, int direct, int depth, int plain) {
  if (!nm || (!plain && is_load_effect_call(nm))) return LR_OPAQUE_DEFINES;
  if (plain) {
    /* (Marshal.load: what CRuby calls back too, whatever Spinel's own
       loader does: a class's _load, an object's marshal_load, the
       argument's to_str, a const_missing where `Marshal` is read; and a
       `load` the program makes for Marshal, asked whether or not the
       source spells the name: a computed define or an alias may make it) */
    static const char *const cb[] = { "load", "marshal_load", "_load", "to_str", "const_missing", NULL };
    int w = 0;
    for (int i = 0; cb[i] && w != LR_OPAQUE_DEFINES; i++) w = lr_most(w, lr_callee_defines(c, cb[i], direct, depth));
    return w;
  }
  int w = lr_named(c, nm) ? lr_callee_defines(c, nm, direct, depth) : 0;
  if (w != LR_OPAQUE_DEFINES && is_new_name(nm)) w = lr_most(w, lr_callee_defines(c, "initialize", direct, depth));
  return w;
}

/* Is k an operator write of an instance variable or a class variable
   (`@x **= 1`), which calls its operator on the value, and which
   lr_node_defines asks for the way it asks for a CallNode's name? A local's,
   one through a call or through an index calls a method too, and a global's
   setter may: those are answered as before, the record not counting what
   they call. */
static int lr_variable_op_write(NodeKind k) {
  return k == NK_InstanceVariableOperatorWriteNode || k == NK_ClassVariableOperatorWriteNode;
}

/* The name a super at node n calls the next method of: the name of the def
   around it (an alias of the def runs it too, and its super still looks up
   the def's name), through the blocks of plain calls between them, as a
   super in a block is its method's. NULL where the tree does not tell: no
   def around it, or a lambda, or the block of a call that may make a
   method of the block or run it on another self (a send, an eval or exec,
   a definer or another load effect, a `new` or a `define`) between them;
   and for a name whose call the record reads by its arguments (a send's
   name, inject's and reduce's operator), which a super passes on unseen,
   or one a builtin may answer by running a block the program stored
   (lr_name_runs_stored_block), but initialize: a builtin's (Enumerator's,
   Thread's, Fiber's, Hash's) runs or keeps the block it is given, the
   caller's, and one that walks its argument (Set's) walks it as a call of
   each on the argument does, which its caller's ask reads */
static const char *lr_super_name(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const int *par = lr_par(c, 1);
  int lim = c->lrec->n;
  for (int p = par && n >= 0 && n < lim ? par[n] : -1; p >= 0 && p < lim; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode) {
      const char *nm = nt_str(nt, p, "name");
      if (!nm || is_send_family(nm) || is_reduce_alias(nm) ||
          (lr_name_runs_stored_block(nm) && !sp_streq(nm, "initialize")))
        return NULL;
      return nm;
    }
    if (k == NK_LambdaNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_ProgramNode) return NULL;
    if (k == NK_BlockNode) {
      int call = par[p];
      const char *cn = call >= 0 && call < lim && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      if (!cn || is_send_family(cn) || is_load_effect_call(cn) || sp_streq(cn, "new") || sp_streq(cn, "define")) return NULL;
    }
  }
  return NULL;
}

/* Does subtree n write local `name` (an assignment or a target of it, at
   any depth), or call binding, through which a local may be written? */
static int lr_local_written(const NodeTable *nt, int n, const char *name) {
  if (n < 0) return 0;
  switch (nt_kind(nt, n)) {
    case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
    case NK_LocalVariableOperatorWriteNode: case NK_LocalVariableTargetNode:
      if (sp_streq(nt_str(nt, n, "name"), name)) return 1;
      break;
    case NK_CallNode:
      if (sp_streq(nt_str(nt, n, "name"), "binding")) return 1;
      break;
    default: break;
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) if (lr_local_written(nt, nt_ref_at(nt, n, i), name)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0;
    const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (lr_local_written(nt, ids[j], name)) return 1;
  }
  return 0;
}

/* The def node whose own block a yield or a block argument at node n
   runs or passes on: the def around it, through the blocks of plain
   calls between them (counted in *blocks), as lr_super_name climbs; -1 where the tree does not
   tell (no def, a lambda, a class body, or the block of a call that may
   run it on another self or keep it as a method's), or where the def is
   not one lr_body_defines is asking: that block is its caller's, which
   only the caller's ask reads, and an ask of statements inside the body
   itself (lr_between_redefines) has no caller */
static int lr_block_def(Compiler *c, int n, int *blocks) {
  const NodeTable *nt = c->nt;
  const int *par = lr_par(c, 1);
  int lim = c->lrec->n;
  *blocks = 0;
  for (int p = par && n >= 0 && n < lim ? par[n] : -1; p >= 0 && p < lim; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode) {
      for (int i = 0; i < c->lrec->ndask; i++) if (c->lrec->dask[i].def == p) return p;
      return -1;
    }
    if (k == NK_BlockNode) ++*blocks;
    if (k == NK_LambdaNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_ProgramNode) return -1;
    if (k == NK_BlockNode) {
      int call = par[p];
      const char *cn = call >= 0 && call < lim && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      if (!cn || is_send_family(cn) || is_eval_exec_family(cn) || is_load_effect_call(cn) || sp_streq(cn, "new") || sp_streq(cn, "define"))
        return -1;
    }
  }
  return -1;
}

/* Is block argument n (`&b`, `&`) the block its def was called with,
   passed on as it came: of the def's block parameter (lr_block_def), the
   anonymous one, or a named one the def never writes? That block is the
   def's caller's, which the caller's ask reads where it is written (a
   literal block among the call's parts, a Symbol's call by its name); any
   other block is a value the record does not follow. */
static int lr_block_passed_on(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int blocks = 0, def = lr_block_def(c, n, &blocks);
  int pn = def >= 0 ? nt_ref(nt, def, "parameters") : -1, bp = pn >= 0 ? nt_ref(nt, pn, "block") : -1;
  if (bp < 0 || nt_kind(nt, bp) != NK_BlockParameterNode) return 0;
  const char *bn = nt_str(nt, bp, "name");
  int e = nt_ref(nt, n, "expression");
  if (e < 0) return !bn;
  /* (read at the depth of the def's scope: a block between that declares
     the name holds its own) */
  return bn && nt_kind(nt, e) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, e, "name"), bn) &&
         nt_int(nt, e, "depth", 0) == blocks && !lr_local_written(nt, nt_ref(nt, def, "body"), bn) && !lr_local_written(nt, pn, bn);
}

/* What may node n, run, do (lr_body_defines): 0 nothing, LR_OPAQUE_WRITES
   write an instance variable or a class variable, LR_OPAQUE_DEFINES define
   or write anything else. With direct, the runtime's own calls back into the
   program are left out; with LR_DEFINES_TREE too, and every def and body
   word counts as one the record follows (where it may not), so the answer
   reads the tree and the program's names alone, never what the record holds
   or has reached (lr_body_followed). While the record watches a name
   (LoadRecord.watch, lr_between_redefines), a def of it, or an alias that
   makes it, defines where the record otherwise follows the def */
static int lr_node_defines_at(Compiler *c, int n, int direct, int depth);
static int lr_node_defines(Compiler *c, int n, int direct, int depth) {
  LoadRecord *r = c->lrec;
  if (n < 0) return 0;
  if (r->nodes_depth >= LR_NODES_DEPTH) return LR_OPAQUE_DEFINES;
  r->nodes_depth++;
  int o = lr_node_defines_at(c, n, direct, depth);
  r->nodes_depth--;
  return o;
}
static int lr_node_defines_at(Compiler *c, int n, int direct, int depth) {
  static const NodeKind kinds[] = {
    NK_DefNode, NK_AliasMethodNode, NK_AliasGlobalVariableNode, NK_UndefNode, NK_YieldNode,
    NK_SuperNode, NK_ForwardingSuperNode, NK_ForwardingArgumentsNode, NK_GlobalVariableWriteNode,
    NK_GlobalVariableOrWriteNode, NK_GlobalVariableAndWriteNode, NK_GlobalVariableOperatorWriteNode,
    NK_GlobalVariableTargetNode };
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  int nc = 0, o = lr_variable_write(k) ? LR_OPAQUE_WRITES : 0;
  const NodeKind *ck = elab_const_write_kinds(&nc);
  int tree = direct == LR_DEFINES_TREE;
  if (k == NK_DefNode && !tree && c->lrec->watch && nt_ref(nt, n, "receiver") < 0 && sp_streq(nt_str(nt, n, "name"), c->lrec->watch))
    return LR_OPAQUE_DEFINES;   /* (the def the ask watches for) */
  if (k == NK_AliasMethodNode && !tree && c->lrec->watch) {   /* (an alias defines the name it makes only) */
    const char *an = nt_str(nt, nt_ref(nt, n, "new_name"), "value");
    return !an || sp_streq(an, c->lrec->watch) ? LR_OPAQUE_DEFINES : 0;
  }
  if ((k == NK_DefNode || lr_body_call(c, n) >= 0) && (tree || lr_body_held(c, n))) return 0;   /* (the record follows it) */
  int word = k == NK_CallNode && lr_body_word(nt, n) && (tree || lr_body_held(c, n));   /* (it follows the word, and asks its defs) */
  /* (a super calls the next method of its def's name: what the program's
     methods of that name may do, a builtin's among them, as a call of the
     name does, lr_call_defines. The block it passes on is the def's
     caller's, which that caller's ask reads where it is written) */
  const char *sup = nt_is_super_kind(k) ? lr_super_name(c, n) : NULL;
  int blocks = 0;
  if (sup) o = lr_most(o, lr_call_defines(c, sup, direct, depth, 0));
  /* (a yield runs the block its def was called with: the caller's, which
     the caller's ask reads where it is written) */
  else if (k == NK_YieldNode && lr_block_def(c, n, &blocks) >= 0) ;
  else for (int i = 0; i < (int)(sizeof kinds / sizeof *kinds); i++) if (k == kinds[i]) return LR_OPAQUE_DEFINES;
  for (int i = 0; i < nc; i++) if (k == ck[i]) return LR_OPAQUE_DEFINES;
  /* (a block passed on, but the def's own as it came, lr_block_passed_on) */
  if (k == NK_BlockArgumentNode && nt_kind(nt, nt_ref(nt, n, "expression")) != NK_SymbolNode && !lr_block_passed_on(c, n))
    return LR_OPAQUE_DEFINES;
  /* (a hook call grafted after a body's def, lr_body_hook, is past the
     walk, which recorded the body without it: a check after the graft
     reads the body as the walk did) */
  if (k == NK_CallNode && nt_int(nt, n, "body_hook", 0)) return o;
  /* (a send of a name the source spells runs the method of that name:
     `__send__(:plus, k)` does what `plus(k)` does; one of a name it cannot
     read is a call the record cannot read, call_sent_name's NULL. A
     program's own method of each send's name on the way, which a receiver
     may answer instead (`x.__send__(:public_send, :m)`), is asked too) */
  if (k == NK_CallNode && !word && !lr_block_eval(c, n)) {
    int used = 0;
    const char *nm = nt_str(nt, n, "name"), *sent = call_sent_name(nt, n, &used);
    o = lr_most(o, lr_call_defines(c, sent, direct, depth, lr_marshal_load(c, n)));
    int an = 0, a = nt_ref(nt, n, "arguments");
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    for (int i = 0; sent != nm && nm && is_send_family(nm) && o != LR_OPAQUE_DEFINES; nm = i < an ? vis_arg_name(nt, av[i++]) : NULL)
      if (lr_named(c, nm)) o = lr_most(o, lr_callee_defines(c, nm, direct, depth));
    /* (inject and reduce with no block call the method their last argument
       names on the accumulator: `[x, y].inject(:plus)` runs x.plus(y), a
       call of that name; one the source does not spell may run any method.
       So does one a send runs, `send(:inject, :plus)`: its arguments are
       the ones after the names the sends take) */
    int blk = nt_ref(nt, n, "block");
    if (o != LR_OPAQUE_DEFINES && sent && (is_reduce_alias(sent)) && (an - used == 1 || an - used == 2) &&
        (blk < 0 || (nt_kind(nt, blk) != NK_BlockNode && nt_kind(nt, blk) != NK_BlockArgumentNode)))
      o = lr_most(o, lr_call_defines(c, vis_arg_name(nt, av[an - 1]), direct, depth, 0));
  }
  if (lr_variable_op_write(k)) o = lr_most(o, lr_call_defines(c, nt_str(nt, n, "binary_operator"), direct, depth, 0));
  if (o != LR_OPAQUE_DEFINES && !direct && !word && lr_node_dispatches(nt, n)) o = lr_most(o, lr_callbacks_define(c, depth));
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr && o != LR_OPAQUE_DEFINES; i++)
    o = lr_most(o, lr_node_defines(c, nt_ref_at(nt, n, i), direct, depth));
  for (int i = 0, na = nt_num_arrs(nt, n); i < na && o != LR_OPAQUE_DEFINES; i++) {
    int m = 0;
    const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m && o != LR_OPAQUE_DEFINES; j++) o = lr_most(o, lr_node_defines(c, ids[j], direct, depth));
  }
  return o;
}

/* What does the body of def node `def`, run, do: define anything (a def, a
   class, module or alias, a call that changes what the record holds or runs
   code it cannot follow (is_load_effect_call), a write of a constant, a
   yield or a super the tree does not place in a def, a block passed on but
   the def's own as it came (lr_block_passed_on), a call of a method of the
   program's that may (lr_callee_defines; `new` runs initialize, a super
   its def's name), or, but with direct,
   a node by which the runtime may call back one that may
   (lr_callbacks_define); a write of a global too, whose setter may call
   back: LR_OPAQUE_DEFINES), write a variable and no more (a class variable
   or an instance variable, its class's, run on a class, or a call of a
   method that does no more: LR_OPAQUE_WRITES), or neither (0)?
   Memoized by the def (LR_KEY_DEFINES; "direct" for the direct answer).

   A def asked again while it is asked (a cycle: a method that calls a
   method of its own name, or one of another that calls it) answers a
   guess, one for the defs the cycle runs through, nothing first. The def
   the cycle comes back to first (the lowest on the stack the answers rest
   on, its root) checks it: when no def of the cycle answered more than
   the guess, the guess holds of them all, at or above the least answer
   the cycle can hold, and their answers are kept; else they are asked
   again with the most they answered, every memo answer stored on the way
   taken back (lr_journal_drop). A def of the cycle over its root leaves
   the check to the root. */
static int lr_body_defines(Compiler *c, int def, int direct, int depth) {
  LoadRecord *r = c->lrec;
  return lr_body_defines_as(c, def, direct, depth, r->watch ? r->watch_key[direct != 0] : direct == LR_DEFINES_TREE ? "tree" : direct ? "direct" : "");
}
/* ...memoized under key */
static int lr_body_defines_as(Compiler *c, int def, int direct, int depth, const char *key) {
  LoadRecord *r = c->lrec;
  const LrHist *h = lr_hist(r, LR_KEY_DEFINES, def, key, 0);
  if (h && h->n) {
    /* (a def asked while it is asked: the cycle's guess, which the asker's
       answer now rests on) */
    for (int k = 0; k < r->ndask; k++)
      if (r->dask[k].def == def && r->dask[k].key == key) {
        if (k < r->dask[r->ndask - 1].low) r->dask[r->ndask - 1].low = k;
        return r->dask[k].g;
      }
    return h->v[h->n - 1].vis;
  }
  if (depth > LR_DEFINES_DEPTH || r->ndask >= (int)(sizeof r->dask / sizeof *r->dask)) return LR_OPAQUE_DEFINES;
  int jr0 = r->nanon_jr, me = r->ndask++, o = 0, none = (int)(sizeof r->dask / sizeof *r->dask);
  r->dask[me].def = def; r->dask[me].key = key;
  r->dask[me].g = me ? r->dask[me - 1].g : 0;
  for (;;) {
    r->dask[me].low = none; r->dask[me].mx = 0;
    lr_version(r, LR_KEY_DEFINES, def, key, (LrDef){ def, LR_OPAQUE, r->dask[me].g, 0, 0, NULL });   /* while it is asked */
    o = lr_node_defines(c, nt_ref(c->nt, def, "parameters"), direct, depth);
    if (o != LR_OPAQUE_DEFINES) o = lr_most(o, lr_node_defines(c, nt_ref(c->nt, def, "body"), direct, depth));
    int most = lr_most(o, r->dask[me].mx);
    if (r->dask[me].low != me || most <= r->dask[me].g) break;
    lr_journal_drop(r, jr0);
    r->dask[me].g = (unsigned char)most;
  }
  r->ndask--;
  LrHist *m = lr_hist(r, LR_KEY_DEFINES, def, key, 0);
  m->v[m->n - 1].vis = (unsigned char)o;
  if (r->dask[me].low < me) {   /* (a def of a cycle whose root is under it: the root checks its answer) */
    struct LrDask *up = &r->dask[me - 1];
    if (r->dask[me].low < up->low) up->low = r->dask[me].low;
    up->mx = (unsigned char)lr_most(up->mx, lr_most(o, r->dask[me].mx));
  }
  /* (once no def is asked, no answer stored rests on a guess: a memo
     answer read under a cycle's guess may hold up a def that met no def
     still asked, so the journal is kept for the root until then) */
  if (!r->ndask && !r->anon_busy) r->nanon_jr = jr0;
  return o;
}

/* What may a method the runtime calls back by itself (a protocol's,
   method_name_implicitly_invoked; one a builtin or a node's syntax
   calls on an object, ic_core_callback) do: 0 nothing, else the most any
   may (LR_OPAQUE_*)? Its direct answer is enough: what it calls back in
   turn is one of these too. Kept once no such method may, or once the
   record is made. */
static int lr_callbacks_define(Compiler *c, int depth) {
  LoadRecord *r = c->lrec;
  if (r->callbacks && !r->watch) return r->callbacks - 1;
  int o = 0;
  for (int i = 0; i < r->nnames && o != LR_OPAQUE_DEFINES; i++)
    if ((i == 0 || strcmp(r->names[i - 1], r->names[i]) != 0) &&
        (method_name_implicitly_invoked(r->names[i]) || ic_core_callback(r->names[i], 0)))
      o = lr_most(o, lr_callee_defines(c, r->names[i], 1, depth));
  /* (kept while a def is asked too: a def's root that finds its guess did
     not hold takes it back with the answers that may rest on the guess,
     lr_journal_drop) */
  if (!r->watch && !r->anon_busy && (!o || r->recorded)) r->callbacks = (unsigned char)(o + 1);
  return o;
}

/* Does owner k's opaque history hold code that may define (LR_OPAQUE_DEFINES)? */
static int lr_opaque_defines(LoadRecord *r, int k) {
  const LrHist *op = lr_hist(r, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
  for (int j = 0; op && j < op->n; j++)
    if (op->v[j].vis == LR_OPAQUE_DEFINES) return 1;
  return 0;
}
/* Does a call of `name` on class cls (its singleton when sg) at p run a
   method of the program's that may define or write something: any one
   it may find but a def whose body does neither (lr_body_defines)? 0 when
   not, else what it may do; *def set when it finds a def */
static int lr_runs_defining(Compiler *c, int cls, int sg, const char *name, LoadPoint p, int *def) {
  const LrDef *d = NULL;
  int o = lr_search(c, cls, sg, name, -1, p, 0, 0, &d, 0);
  if (o == ELAB_NO) return 0;
  if (o == ELAB_YES && d && d->kind == LR_DEF) return *def = 1, lr_body_defines(c, d->node, 0, 0);
  return o == ELAB_YES && d && (d->kind == LR_READER || d->kind == LR_WRITER) ? LR_OPAQUE_WRITES : LR_OPAQUE_DEFINES;
}

/* Does call `node` on class cls (in its singleton when sg) run code the
   record cannot follow: a send, an eval of a String, or a method of the
   program that may define or write something (lr_runs_defining), called
   on the class (its singleton method, from its body or through its
   constant) or from its body (a top-level one)? 0 when not, else what it
   may do (LR_OPAQUE_*) */
static int lr_opaque_call(Compiler *c, int node, int cls, int sg) {
  const NodeTable *nt = c->nt;
  if (nt_pass_flag(nt, node, NT_PF_EVENT_HOOK)) return 0;   /* (the call of a hook the record fires: it asked for it) */
  const char *nm = nt_str(nt, node, "name");
  int recv = nt_ref(nt, node, "receiver");
  LoadPoint p = elab_point_of(c, node);
  int bare = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
  if (is_send_family(nm) || (is_eval_exec_family(nm) && nt_ref(nt, node, "block") < 0)) return LR_OPAQUE_DEFINES;
  int def = 0, on = sg ? 0 : lr_runs_defining(c, cls, 1, nm, p, &def), top = bare ? lr_runs_defining(c, LR_MAIN, 0, nm, p, &def) : 0;
  /* (the block of a call that runs a def of the program's, which may
     yield it or pass it on: what it may do, read where it is written, as a
     method body's call reads it among its parts. A Symbol's block is one
     by then, a call of the Symbol's name. Any other block passed, a value
     the record does not follow, may define) */
  int o = on > top ? on : top, blk = nt_ref(nt, node, "block");
  if (o != LR_OPAQUE_DEFINES && def && blk >= 0)
    o = nt_kind(nt, blk) == NK_BlockNode ? lr_most(o, lr_node_defines(c, blk, 0, 0)) : LR_OPAQUE_DEFINES;
  return o;
}
/* Is call `node` (named nm) a definition form a statement may hold in its
   parts (`r = attr_reader :a`, `p(private :b)`, `memoize private def c`):
   one that gives, takes or sets methods its arguments name? */
static int lr_nested_form(const char *nm) {
  return nm && (visibility_of_name(nm) || class_method_vis_of_name(nm) || is_method_naming_call(nm) ||
                is_attr_decl_reader(nm) || is_attr_decl_writer(nm));
}

/* A definition form a visibility word takes as its argument, whose value
   names the methods it defines (`private attr_accessor :a`: [:a, :a=],
   `private define_method(:m) { }`, `private alias_method :a, :b`): 1 when
   it is one, its methods then set to bvis on (cls, sg) at the word's node */
static int lr_wrapped_vis(ElabRec *x, int call, int cls, int sg, int node, int bvis, int may) {
  const NodeTable *nt = x->c->nt;
  const char *nm = nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  int an = nm ? nt_ref(nt, call, "arguments") : -1, ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (is_attr_decl_reader(nm) || is_attr_decl_writer(nm)) {
    for (int i = 0; i < ac; i++) {
      const char *a = vis_arg_name(nt, av[i]);
      char w[256];
      if (is_attr_decl_reader(nm)) lr_method(x, cls, sg, a, node, LR_VIS, bvis, may, NULL);
      if (a && is_attr_decl_writer(nm) && snprintf(w, sizeof w, "%s=", a) < (int)sizeof w)
        lr_method(x, cls, sg, w, node, LR_VIS, bvis, may, NULL);
    }
    return 1;
  }
  if ((is_define_method_name(nm) || is_alias_method_name(nm)) && ac > 0) {
    lr_method(x, cls, sg, vis_arg_name(nt, av[0]), node, LR_VIS, bvis, may, NULL);
    return 1;
  }
  return 0;
}

/* The hook a mixin of kind kind fires on its module (definition_form_hooks):
   included, extended, prepended; NULL for a singleton class's prepend */
static const char *lr_mix_hook(int kind) {
  return kind == LR_INCLUDE ? "included" : kind == LR_EXTEND ? "extended" : kind == LR_PREPEND ? "prepended" : NULL;
}

/* A mixin the walk has recorded at the statement it is recording, of
   module mod (named by the argument arg) into class cls, whose hook the
   program may define: noted for the scope walk to fire as it leaves the
   statement (elab_fire_after) */
static void lr_mix_event(ElabRec *x, int cls, int node, int arg, int mod, int kind) {
  LoadRecord *r = x->r;
  const char *hook = lr_mix_hook(kind);
  if (x->unplaced || !r->walk || !hook || cls < 0 || nt_int(x->c->nt, arg, "incl_prewalk", 0) || !lr_named(x->c, hook)) return;
  r->ev = lr_grow(r->ev, &r->cev, r->nev, sizeof *r->ev);
  char *copy = sp_xstrdup(hook);
  r->ev[r->nev] = (LrEvent){ .stmt = x->cur, .cls = cls, .node = node, .mod = mod, .arg = arg, .mix = (unsigned char)(kind + 1), .name = copy };
  r->nev++;
}

static int lr_runs(Compiler *c, int cls, const char *name, LoadPoint p);

/* Does a method of the program's answer the call nm (`remove_method`) at
   node, on class cls (its singleton when sg)? Then the call runs that,
   removes nothing and fires no hook. On a class the method is found on its
   singleton's chain. On a singleton class (a `class << X` body) the record
   does not hold the singleton class's own singleton, where an extend of a
   module would put one: a program that defines a method of the name is
   taken to answer it. */
static int lr_remove_shadowed(Compiler *c, int node, const char *nm, int cls, int sg) {
  return sg ? lr_defines(c->lrec, nm) : lr_runs(c, cls, nm, elab_point_of(c, node)) == ELAB_YES;
}

/* A call statement's definitions: attrs, aliases, visibility, mixins,
   define_method, undef_method / remove_method, on the class its receiver
   names. vs is the frame's visibility state, which an attr form or a
   define_method takes on its frame's own definee (self). A visibility word
   given a definition form records that form and sets the methods it
   defines; private_class_method and public_class_method set the class's
   singleton methods. nested: a form the statement holds in its parts
   (lr_nested_part), whose own call the form's answers (lr_form_runs, an opaque
   call) are not asked of. */
/* Does a mixin call name a class where a module is expected (`include K`,
   `extend String`): one of the program's, a builtin one the program reopens,
   or a builtin class by name? CRuby checks every argument before mixing any
   in, so the statement raises TypeError and brings nothing. */
static int lr_mix_names_class(Compiler *c, const int *av, int ac) {
  const NodeTable *nt = c->nt;
  for (int i = 0; i < ac; i++) {
    int m = lr_class_ref_at(c, av[i], NULL);
    if (m >= 0 && m < c->nclasses) { if (!comp_class_is_module(c, &c->classes[m])) return 1; continue; }
    const char *nm = nt_kind(nt, av[i]) == NK_ConstantReadNode ? nt_str(nt, av[i], "name") : NULL;
    if (nm && m == LR_UNKNOWN_CLASS && is_builtin_class_name(nm) && !is_builtin_module_name(nm)) return 1;
  }
  return 0;
}

/* The statement list a frame's statements are in: a file's, a class or
   module body's; -1 for any other frame */
static int lr_frame_body(const NodeTable *nt, int fnode) {
  if (fnode < 0) return -1;
  NodeKind k = nt_kind(nt, fnode);
  if (k == NK_ProgramNode) return nt_ref(nt, fnode, "statements");
  if (nt_is_class_or_mod_kind(k)) return class_def_body(nt, fnode);
  if (k == NK_SingletonClassNode) return nt_ref(nt, fnode, "body");
  /* a class_eval frame: its block's statements (#10785) */
  if (k == NK_CallNode && is_class_eval_family(nt_str(nt, fnode, "name"))) {
    int blk = nt_ref(nt, fnode, "block");
    return blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
  }
  return -1;
}
/* Is mixin m, of call node on class cls, one an explicit receiver names
   -- `K.include M` at the top level, in another class's body or in K's
   own -- as a statement of that frame's list
   that always runs there, an include or a prepend of a module of the
   program or a core module, on a class of the program or a builtin's
   reopening (desugar_explicit_receiver_mixin makes an empty one for a
   builtin the program does not reopen)? */
static int lr_foreign_mixin(ElabRec *x, int node, const LrMixin *m, int cls, int fc, int sg, int nested) {
  const NodeTable *nt = x->c->nt;
  int recv = nt_ref(nt, node, "receiver");
  if (nested || x->unplaced || !m->applied || m->cond || cls < 0 || cls >= x->c->nclasses) return 0;
  if (sg) {
    /* a singleton's: `include M` in a `class << self` / `class << K` body,
       or `K.singleton_class.prepend M` */
    int sbody = m->open >= 0 && nt_kind(nt, m->open) == NK_SingletonClassNode;
    if (m->kind != LR_EXTEND && m->kind != LR_SG_PREPEND) return 0;
    if (sbody ? !(recv < 0 || nt_kind(nt, recv) == NK_SelfNode) : !nt_self_singleton_class(nt, recv) &&
        !(recv >= 0 && nt_kind(nt, recv) == NK_CallNode && is_singleton_class_name(nt_str(nt, recv, "name")))) return 0;
  }
  else if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    /* `include M` in a class_eval block of the class's own, in its body:
       the block's statement is the class's, as a body's is, but stands in
       no body the passes walk (#10785) */
    if (cls != fc || m->open < 0 || nt_kind(nt, m->open) != NK_CallNode) return 0;
    if (m->kind != LR_INCLUDE && m->kind != LR_PREPEND && m->kind != LR_EXTEND) return 0;
  }
  else {
    if (!nt_is_const_ref_kind(nt_kind(nt, recv))) return 0;
    if (m->kind != LR_INCLUDE && m->kind != LR_PREPEND && m->kind != LR_EXTEND) return 0;
  }
  /* a module of the program's, or a core module by its name (Comparable) */
  if (m->mod >= x->c->nclasses) return 0;
  if (m->mod >= 0 && !comp_class_is_module(x->c, &x->c->classes[m->mod])) return 0;
  if (m->mod < 0 && !(m->ref >= 0 && nt_kind(nt, m->ref) == NK_ConstantReadNode &&
                      is_builtin_module_name(nt_str(nt, m->ref, "name")))) return 0;
  const char *cn = x->c->classes[cls].name;
  if (!cn) return 0;
  int body = lr_frame_body(nt, m->open), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) if (bb[i] == node) return 1;
  return 0;
}

/* Is call `node` main's own `protected` word: bare or on self, in main's frame? main has no `protected`
   (a Module's method): the word raises where it runs (codegen's) and changes no visibility, so the record
   takes none of it. Its arguments are run first, as any call's are: a def or a form among them is
   recorded by the walk of the statement's parts, as an ordinary call's arguments are. */
static int lr_main_protected(ElabRec *x, int node, int fc, int fs) {
  const NodeTable *nt = x->c->nt;
  const char *nm = nt_str(nt, node, "name");
  int recv = nt_ref(nt, node, "receiver"), sg;
  if (!nm || visibility_of_name(nm) != BVIS_PROTECTED || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode)) return 0;
  return lr_receiver(x, recv, fc, fs, &sg, 0) == LR_MAIN && !sg;
}
/* The parts of a form's operands that run where the form does, scanned for main's `protected` (lr_main_protected):
   a block, a lambda, a body and a conditional part (the right side of `&&`) are not run in place. */
typedef struct { ElabRec *x; int fc, fs, hit; } LrProtScan;
static int lr_prot_scan_part(void *ud, int ch, ElabPos *q) {
  LrProtScan *n = ud;
  NodeKind k = nt_kind(n->x->c->nt, ch);
  if (q->may || q->defer || (q->bits & LR_LATE) || nt_is_module_body_kind(k) ||
      k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode || k == NK_DefinedNode || k == NK_RescueModifierNode ||
      (k == NK_BeginNode && nt_ref(n->x->c->nt, ch, "rescue_clause") >= 0)) return 0;   /* (a rescue may catch what raises inside) */
  if (k == NK_CallNode && lr_main_protected(n->x, ch, n->fc, n->fs)) n->hit = 1;
  return !n->hit;
}
/* ...is an operand of call node Kernel's `raise` or `fail` (`module_function :a, raise("stop")`): the operands run before the word,
   so a raise among them leaves it and none of its names changes? Only a call of that name with no receiver, where the program
   defines no method of the name (one of its own could answer instead), and itself an operand, which runs whenever the word's
   operands do: a raise in a block, behind `&&` or in a rescue modifier is not asked */
static int lr_raise_operand(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, node, &ac);
  for (int i = 0; i < ac; i++) {
    const char *nm = nt_kind(nt, av[i]) == NK_CallNode && nt_ref(nt, av[i], "receiver") < 0 ? nt_str(nt, av[i], "name") : NULL;
    if (nm && is_raise_alias(nm) && !lr_named(c, nm)) return 1;
  }
  return 0;
}
/* Does call `node` never finish where it runs, because main's `protected` is among its operands, however deep, or Kernel's `raise` is one
   (`private(protected(public(:m)))`)? Its own effect is then none (the operands before the word run, as parts of the
   statement, and the word raises), and codegen reads the mark to run them. A form is the call asked: any other
   call's operands are parts the walk of its statement already enters. */
static int lr_form_never_runs(ElabRec *x, int node, int fc, int fs) {
  const NodeTable *nt = x->c->nt;
  if (lr_main_protected(x, node, fc, fs)) return 1;
  if (!lr_nested_form(nt_str(nt, node, "name"))) return 0;
  if (lr_raise_operand(x->c, node)) return 1;
  LrProtScan n = { x, fc, fs, 0 };
  ElabPos at = { .e = 0, .top = -1, .frame = -1, .rep = -1, .list = -1, .kind = EP_NEW };
  elab_parts(x->c, node, &at, lr_prot_scan_part, &n);
  return n.hit;
}
static int lr_const_root_undefined(const NodeTable *nt, int n);
static int lr_const_path_fails(Compiler *c, int n);
static int lr_const_root_later(Compiler *c, int n);
/* Is node written in the body of frame node f, with no method, lambda or
   block between? */
static int lr_written_in(Compiler *c, int node, int f) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par || f < 0) return 0;
  for (int a = node; a >= 0 && a < nt->count && par[a] >= 0; a = par[a]) {
    NodeKind k = nt_kind(nt, par[a]);
    if (par[a] == f) return 1;
    if (nt_is_callable_kind(k)) return 0;
  }
  return 0;
}
static int lr_sg_chain_find(Compiler *c, int cls, const char *name, LoadPoint p, const LrDef **out, int *found);
static void lr_call(ElabRec *x, int node, int fc, int fs, unsigned char *vs, int fnode, int may, int nested) {
  const NodeTable *nt = x->c->nt;
  const char *nm = nt_str(nt, node, "name");
  int sg, recv = nt_ref(nt, node, "receiver"), cls = lr_receiver(x, recv, fc, fs, &sg, 0), an = nt_ref(nt, node, "arguments"), ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  /* `K.send(:include, M)`: the mixin `K.include(M)`; `K.send(:private, :m)`, the word (vis_word_call) */
  int sent_args = 0;
  const char *sent = nm && is_send_family(nm) ? call_sent_name(nt, node, &sent_args) : NULL;
  if (sent && sent_args < ac && (is_mixin_call(sent) || vis_word_call(nt, node, NULL))) { nm = sent; av += sent_args; ac -= sent_args; }
  /* An unreachable mixin cannot hide a method's recorded history. */
  int mix = nm && is_mixin_call(nm);
  if (mix && nt_int(nt, node, "refusal_dead", 0)) return;
  /* `singleton_class.attr_reader :x` in a class or module body: an attr of
     the body's singleton, as `class << self; attr_reader :x; end` records */
  if (nm && (is_attr_decl_reader(nm) || is_attr_decl_writer(nm)) && fc >= 0 && fs == LR_FS_NONE &&
      nt_self_singleton_class(nt, recv)) { cls = fc; sg = 1; }
  /* `singleton_class.include M` in a body, `K.singleton_class.prepend M`: a
     mixin of the singleton, as in `class << K` */
  else if (mix && recv >= 0 && nt_kind(nt, recv) == NK_CallNode &&
           is_singleton_class_name(nt_str(nt, recv, "name")) && nt_ref(nt, recv, "arguments") < 0 &&
           nt_ref(nt, recv, "block") < 0) {
    int in = nt_ref(nt, recv, "receiver");
    if (in < 0 || nt_kind(nt, in) == NK_SelfNode) { cls = fc >= 0 && fs == LR_FS_NONE ? fc : LR_UNKNOWN_CLASS; sg = 1; }
    else {
      if (!x->unplaced) lr_place_ref(x->r, nt, in, x->cur, 0);
      cls = lr_class_ref_at(x->c, in, NULL); sg = 1;
    }
  }
  int bvis = visibility_of_name(nm), cvis = class_method_vis_of_name(nm), opaque = 0;
  int self = recv < 0 || nt_kind(nt, recv) == NK_SelfNode, st = self ? *vs : BVIS_PUBLIC;
  if (lr_form_never_runs(x, node, fc, fs)) {
    if (!lr_main_protected(x, node, fc, fs)) nt_node_set_int((NodeTable *)nt, node, "form_raises", 1);
    return;
  }
  if (!nested && nm && (bvis || is_method_naming_call(nm) || mix)) lr_form_runs(x, node, cls, sg, may);
  if (bvis && !ac && self) {
    /* the frame's visibility from here on: kept by the frame's node, so
       also in a body whose class the record does not know */
    *vs = (unsigned char)bvis;
    if (!x->unplaced) lr_version(x->r, LR_KEY_VIS, fnode, "", (LrDef){ node, LR_VIS, (unsigned char)bvis, (unsigned char)may, 0, NULL });
    return;
  }
  /* a mixin onto a receiver the record holds no class of (`o.extend M` on an object): the module has a position the
     record cannot list, which the queries of a module's `super` take as not known */
  if (mix && cls < LR_MAIN)
    for (int i = 0; i < ac; i++) {
      int m = lr_class_ref_at(x->c, av[i], NULL);
      LrClass *mk = m >= LR_MAIN ? lr_class(x->r, m) : NULL;
      if (mk) mk->unheld = 1;
    }
  if (!nm || cls < LR_MAIN) return;
  /* (the names as far as the word reaches, module_function's private only where it copies none: lr_word_reach) */
  int mfc, mfr = lr_word_reach(x->c, node, cls, sg, &mfc, NULL), nk = 0, endm = -1;   /* (endm: whether the reach ends at a name that is missing, asked once) */
  if (mfr == LR_MF_INERT) return;
  if ((bvis || cvis) && (mfr != INT_MAX || (bvis && !sg)) && !lr_word_is_mf(nt, node) && !(cvis && sg)) {   /* (a name past the reach the word has not changed, or one whose presence the run's cells decide, which a method's body makes: asked again, lr_words_refine) */
    LoadRecord *r = x->r;
    if (r->npword == r->cpword) r->pword = sp_xrealloc(r->pword, sizeof *r->pword * (size_t)(r->cpword = r->cpword ? 2 * r->cpword : 8));
    r->pword[r->npword++] = (struct LrPWord){ node, cls, sg, bvis ? sg : 1, bvis ? bvis : cvis, mfr, !bvis };
  }
  if (!mfc) bvis = BVIS_PRIVATE;
  int attr_r = is_attr_decl_reader(nm), attr_w = is_attr_decl_writer(nm);
  int naming = bvis || cvis || attr_r || attr_w || is_method_naming_call(nm), dm = is_define_method_name(nm) || is_define_singleton_method_name(nm);
  /* `include A, B` puts A nearest the class (ancestors [C, A, B]), as
     `include B` then `include A` would, and so do prepend and extend: the
     arguments of a mixin are recorded last first */
  /* `include M` where the class's own `def self.include` (or a
     superclass's) is what the call finds: that method runs, and it mixes
     nothing in by itself. The call is the program's, which may do anything
     (codegen reads the mark and emits it as a call) */
  const LrDef *own = NULL;
  int oc = cls;
  if (mix && !sg && cls >= 0 && !nested && !nt_int(nt, node, "sclass_mixin", 0) &&
      lr_sg_chain_find(x->c, cls, nm, elab_point_of(x->c, node), &own, &oc) == ELAB_YES) {
    /* an alias (`alias include ci` in `class << self`) runs the method it
       took: the version of its target on the class that holds the alias,
       as it stood at the alias. An alias of the builtin itself (`alias
       include prepend`) finds no method of the program's there, and is
       left to the builtin's mixin, as before. */
    for (int step = 0; own && own->kind == LR_ALIAS && own->target && step < 8; step++) {
      /* an alias found through an extended module is that module's: its
         target is the module's instance method, which this search does
         not walk, so it keeps the builtin mixin as before */
      int an = own->node;
      if (an < 0 || an >= x->c->node_cap || x->c->node_cbody[an] != oc) { own = NULL; break; }
      const LrDef *to = NULL;
      int tc = oc;
      if (lr_sg_chain_find(x->c, oc, own->target, elab_point_of(x->c, own->node), &to, &tc) != ELAB_YES) { own = NULL; break; }
      own = to; oc = tc;
    }
    /* the definition the call finds there: a def or a define_method, by
       its node (codegen reads its body) */
    int dn = own && (own->kind == LR_DEF || own->kind == LR_DEFINE_METHOD) ? own->node : -1;
    if (dn >= 0) {
      nt_node_set_int((NodeTable *)nt, node, "mixin_own_call", dn + 1);
      mix = 0; naming = 0;
    }
  }
  for (int j = 0; j < ac; j++) {
    int i = mix ? ac - 1 - j : j;
    const char *an_ = vis_arg_name(nt, av[i]);
    NodeKind ak = nt_kind(nt, av[i]);
    int en = 1;
    const int *ev = &av[i];
    if ((bvis || cvis) && ak == NK_ArrayNode) ev = nt_arr(nt, av[i], "elements", &en);   /* private [:a, :b] */
    if (bvis && ak == NK_CallNode && lr_nested_form(nt_str(nt, av[i], "name"))) {
      lr_call(x, av[i], fc, fs, vs, fnode, may, 1);
      if (lr_wrapped_vis(x, av[i], cls, sg, node, bvis, may)) continue;
    }
    for (int k = 0; (bvis || cvis) && ak == NK_ArrayNode && k < en; k++)
      if (!vis_arg_name(nt, ev[k])) opaque = LR_OPAQUE_DEFINES;
    if (!an_ && ak != NK_DefNode && (ak != NK_ArrayNode || !(bvis || cvis)) && naming && (!dm || i == 0)) opaque = LR_OPAQUE_DEFINES;   /* a computed name */
    if ((bvis || cvis) && ak == NK_DefNode) {
      /* private def m, private_class_method def self.m */
      /* (a def counts among the word's names as lr_word_reach counts it: past the reach it is made, an argument runs first,
         with the visibility of its section, and the word has not changed it) */
      int past = nk >= mfr && !lr_word_is_mf(nt, node);
      lr_def(x, av[i], cls, sg, bvis && !past ? bvis : *vs, may);
      x->cut = (unsigned char)past;
      if (cvis && !sg && nt_ref(nt, av[i], "receiver") >= 0) lr_method(x, cls, 1, nt_str(nt, av[i], "name"), node, LR_VIS, cvis, may, NULL);
      x->cut = 0;
      nk++;
    }
    else if (bvis || cvis)
      for (int k = 0; k < en && (!cvis || !sg); k++, nk++) {
        /* (a name past the word's reach has its entry too, as the word names it, which the word has not changed: cut;
           module_function's copies and privates are made of the names it reaches only) */
        int past = nk >= mfr, wv = bvis ? bvis : cvis;
        if (past && lr_word_is_mf(nt, node)) break;
        /* (past a name the word raises NameError for, the names keep the visibility they had: the word's entry says so;
           past one the record cannot tell, as the word names them) */
        if (past && (endm < 0 ? (endm = lr_word_end_missing(x->c, node, cls, sg, mfr)) : endm)) {
          int pv = lr_vis_at(x->c, cls, vis_arg_name(nt, ev[k]), bvis ? sg : 1, elab_point_of(x->c, node));
          if (pv >= 0) wv = pv == SP_VIS_PRIVATE ? BVIS_PRIVATE : pv == SP_VIS_PROTECTED ? BVIS_PROTECTED : BVIS_PUBLIC;
        }
        x->cut = (unsigned char)past;
        lr_method(x, cls, bvis ? sg : 1, vis_arg_name(nt, ev[k]), node, LR_VIS, wv, may, NULL);
        x->cut = 0;
      }
    else if (attr_r || attr_w) {
      if (attr_r) lr_method(x, cls, sg, an_, node, LR_READER, st, may, NULL);
      char w[256];
      if (an_ && attr_w && snprintf(w, sizeof w, "%s=", an_) < (int)sizeof w)
        lr_method(x, cls, sg, w, node, LR_WRITER, st, may, NULL);
    }
    else if (mix) {
      LrClass *k = lr_class(x->r, cls);
      /* `extend self` in a module's own body: an extend of the module on
         itself, at its point (CRuby's model: the module's singleton gets
         the module as a mixin) */
      int mod = nt_kind(nt, av[i]) == NK_SelfNode && self && !sg && cls == fc && fs == LR_FS_NONE &&
                fnode >= 0 && class_def_is_module(nt, fnode) && is_extend_name(nm)
                ? cls : lr_class_ref_at(x->c, av[i], NULL);
      /* a class among the arguments: TypeError where the statement runs
         (codegen reads the mark), and no mixin, not of the modules beside it */
      if (lr_mix_names_class(x->c, av, ac)) { nt_node_set_int((NodeTable *)nt, node, "mixin_class_arg", 1); continue; }
      /* an argument whose lookup fails (a constant the program defines
         nowhere, or `Known::Thing` where Known holds no Thing): the
         statement raises NameError where it runs, before it mixes any in,
         so it is no mixin and defines nothing (codegen reads the mark) */
      int fail = -1, later = 0;
      for (int q = 0; q < ac && fail < 0; q++)
        if (q == i ? mod < 0 : lr_class_ref_at(x->c, av[q], NULL) < 0) {
          if (q != i || mod != LR_LATER) fail = lr_const_path_fails(x->c, av[q]);
          /* (a statement written in the body the walk is in: one the
             walk made of a hook's body, on the class the hook was given,
             stands in no body of the source) */
          if (fail < 0 && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && lr_written_in(x->c, node, fnode))
            later = (fail = lr_const_root_later(x->c, av[q])) >= 0;
        }
      /* (a name the program defines further down: a bare statement of a
         body raises too, which codegen reads; one it defines nowhere may
         be a module the compiler supplies, FFI's, and stays a declaration there) */
      if (later) nt_node_set_int((NodeTable *)nt, node, "mixin_const_later", 1);
      if (fail >= 0) {
        int path = nt_kind(nt, fail) == NK_ConstantPathNode && nt_ref(nt, fail, "parent") >= 0;
        nt_node_set_int((NodeTable *)nt, node, path ? "mixin_undefined_path" : "mixin_undefined_const", path ? fail + 1 : 1);
        continue;
      }
      if (mod < 0 && mod != LR_LATER) opaque = LR_OPAQUE_DEFINES;
      /* `include M unless include?(M)` (desugar_guarded_include): an ancestor
         already, M is included again by nothing, and its hook does not fire */
      if (mod >= 0 && !sg && lr_mix_kind(nt, node, nm, sg) == LR_INCLUDE && nt_int(nt, node, "guarded_include", 0) &&
          lr_mixes_in(x->c, cls, mod, 0)) {
        nt_node_set_int((NodeTable *)nt, node, "mixin_already", 1);
        continue;
      }
      if (!k) continue;
      k->mix = lr_grow(k->mix, &k->cmix, k->nmix, sizeof *k->mix);
      x->r->hgen++;
      LrStmt f;
      const LrStmt *stmt = x->unplaced ? NULL : lr_form_stmt(x->c, node, &f);
      LrMixKind kind = lr_mix_kind(nt, node, nm, sg);
      int conditional_reopen = stmt && stmt->bmay && kind == LR_PREPEND && cls == lr_core(x->r, CORE_STRING);
      k->mix[k->nmix++] = (LrMixin){ node, kind, mod, av[i], .cond = stmt && (stmt->fmay || conditional_reopen),
                                     .applied = !conditional_reopen && lr_stmt_applied(stmt, x->unplaced, may == LR_MAY_IN ? 0 : may) == 1, .open = fnode,
                                     .unplaced = x->unplaced != 0, .may = may == LR_MAY_IN };
      /* `K.include M` in another class's body or at the top level, on a
         class of the program: a mixin the passes take as one of K's
         bodies' (elab_all_bodies), so the statement itself does nothing
         where it runs (lr_foreign_mixin) */
      if (lr_foreign_mixin(x, node, &k->mix[k->nmix - 1], cls, fc, sg, nested))
        nt_node_set_int((NodeTable *)nt, node, "mixin_by_record", 1);
      /* include, extend or prepend on the body's own class: the module's
         hook fires after it (elab_fire_after) */
      if (mod >= 0 && !nested && fs == LR_FS_NONE && !sg &&
          ((cls == fc && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)) || nt_int(nt, node, "mixin_by_record", 0)))
        lr_mix_event(x, cls, node, av[i], mod, lr_mix_kind(nt, node, nm, sg));
    }
    else if (is_undef_method_name(nm) || is_remove_method_name(nm)) {
      if (is_remove_method_name(nm) && lr_remove_shadowed(x->c, node, nm, cls, sg)) opaque = LR_OPAQUE_DEFINES;   /* (a program method answers: it may do anything) */
      else lr_method(x, cls, sg, an_, node, is_undef_method_name(nm) ? LR_UNDEF : LR_REMOVE, *vs, may, NULL);
    }
  }
  /* A placed builtin definer can only change its recorded side. */
  if (x->r->auto_pending && dm && ac && !vis_arg_name(nt, av[0]) &&
      node < x->r->nauto_forms && !x->unplaced && x->cur >= 0 &&
      !x->r->st[x->cur].kept && !lr_defines(x->r, nm)) {
    LrClass *k = lr_class(x->r, cls);
    if (k) {
      k->auto_computed |= 1u << (sg || is_define_singleton_method_name(nm));
      if (st == BVIS_MODULE_FUNCTION) k->auto_computed |= 2;
      x->r->auto_forms[node] |= LR_AUTO_COMPUTED;
    }
  }
  /* (main's own define_method defines a public method whatever the section's visibility, as in CRuby) */
  if (dm && ac > 0)
    lr_method(x, cls, sg || is_define_singleton_method_name(nm), vis_arg_name(nt, av[0]), node, LR_DEFINE_METHOD,
              is_define_singleton_method_name(nm) || (cls == LR_MAIN && !sg) ? BVIS_PUBLIC : st, may, NULL);
  if (is_alias_method_name(nm) && ac == 2)
    lr_method(x, cls, sg, vis_arg_name(nt, av[0]), node, LR_ALIAS, *vs, may, vis_arg_name(nt, av[1]));
  /* code the record cannot follow, run on a class (lr_opaque_call) */
  if (!naming && !mix && !nested) {
    opaque = lr_opaque_call(x->c, node, cls, sg);
    lr_settle_add(x->r, SET_OPAQUE, node, cls, sg, may, 0, NULL);
  }
  if (opaque && cls >= 0 && !x->unplaced)
    lr_version(x->r, LR_KEY_OPAQUE, lr_const_owner(cls), "", (LrDef){ node, LR_OPAQUE, (unsigned char)opaque, (unsigned char)may, 0, NULL });
}

/* The definition forms statement node p (standing at pp, in the frame fc,
   fs) holds in its parts, not as itself nor in a statement of its own: a
   def in an argument or a written value (`memoize def m`, `x = def y`), a
   definition form whose value is used (`r = attr_writer :c`, `p(attr_reader
   :e)`, `x = private def m`, a bare `p(private)` too). Each part is where
   elab_child puts it: a statement list, a lone statement and a body run
   later are the walk's, as are the bodies with a self of their own (a
   class's, a block's, a lambda's); `defined?(private)` runs nothing. Off
   the statement's path a part may not run where it would not on the path
   (elab_parts: a branch of `c ? attr_reader(:a) : nil`, the right side of
   `&&`). A form records its own arguments (lr_call). */
typedef struct { ElabRec *x; int fc, fs, fnode; unsigned char *vs; } LrNested;
static void lr_autoload(ElabRec *x, int node, int fc, int fs, int may);
static int lr_header_builtin(LoadRecord *r, int node);
static void lr_body_stmt_forms(ElabRec *x, int ci, int fnode, const int *st, int from, int to, unsigned char *vs, int nested, int may);
static const int *lr_body_stmts(const NodeTable *nt, int body, int *n, int *one);
static int lr_runs_up_to(const NodeTable *nt, const int *par, int n, int node, int top);
static int lr_jumps(const NodeTable *nt, int node);
static void lr_nested_header(ElabRec *x, int node, int e) {
  const NodeTable *nt = x->c->nt;
  LoadRecord *r = x->r;
  int owner, ci = elab_header_class(x->c, node, &owner, NULL), cp = nt_ref(nt, node, "constant_path");
  LrClass *kc = ci >= 0 ? lr_class(r, ci) : NULL;
  if (!kc || kc->nopen || kc->vconst || cp < 0 || lr_header_builtin(r, node)) return;
  owner = owner >= LR_MAIN ? lr_const_owner(owner) : nt_kind(nt, cp) == NK_ConstantReadNode ?
    lr_const_scope_owner(x->c, e) : lr_const_owner(x->c->classes[ci].enclosing_class);
  lr_write(r, ELAB_CONST, owner, lr_written_name(nt, cp), node, 0, r->st[e].may);
  /* (not an opening of the class: its body's definitions stay unplaced,
     as no statement of the load phase runs them) */
  kc->vconst = 1;
}
/* May body statement st leave its class body early: a jump, or a bare raise or fail statement? (a raise under a
   modifier or a condition is no such statement) */
static int lr_body_leaves(const NodeTable *nt, int st) {
  return lr_jumps(nt, st) || (nt_kind(nt, st) == NK_CallNode && nt_ref(nt, st, "receiver") < 0 && is_raise_alias(nt_str(nt, st, "name")));
}
/* (an alias has no version the run tells apart, no cell: one in a placed body that may not run where its statement
   does is taken as run with the body, as a top-level body's under `if` is, lr_nested_body) */
static int lr_alias_form(const NodeTable *nt, int id) {
  if (nt_kind(nt, id) == NK_AliasMethodNode) return 1;
  const char *n = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  return n && is_alias_method_name(n);
}

/* Does every part of statement top that runs ahead of node (lr_child_first, at each parent up from node in par)
   raise nothing (prog_stmt_quiet)? */
static int lr_child_first(const NodeTable *nt, int p, int x, int y);
static int lr_quiet_ahead(const NodeTable *nt, const int *par, int node, int top) {
  for (int v = node; v >= 0 && v != top && par[v] >= 0; v = par[v]) {
    int p = par[v], nr = nt_num_refs(nt, p), na = nt_num_arrs(nt, p);
    for (int i = 0; i < nr + na; i++) {
      int m = 1, one = i < nr ? nt_ref_at(nt, p, i) : -1;
      const int *ch = i < nr ? &one : nt_arr_at(nt, p, i - nr, &m);
      for (int j = 0; j < m; j++)
        if (ch[j] >= 0 && ch[j] != v && lr_child_first(nt, p, ch[j], v) && !prog_stmt_quiet(nt, ch[j])) return 0;
    }
  }
  return 1;
}
/* A class or module body in a value (`z = [(class K; def m = 1; end; 0)]`) runs where its statement does, as a
   top-level body's statements do: where it surely runs whenever the statement runs (lr_runs_up_to: no condition,
   rescue, block, lambda or safe navigation between), its forms are recorded placed at the statement, in the order
   lr_run_order gives against the calls the statement holds, up to the first that may leave the body early (the rest
   stays unplaced, lr_body_defs: LrNbody.placed counts the recorded, LrNbody.vs is the visibility they left). A body
   held (lr_nested_hold: LrNbody.held) and any other keeps all its forms unplaced, as before.
   Each placed statement keeps the frame facts a top-level body's statement has (LrNbody.f, lr_form_stmt): the body
   opened runs whole, where the blocks around its statement surely run it (LrStmt.skip, unsure), and in a rescued
   begin a statement of it after one that may raise may not run where its statement does (prog_rescue_sure), nor any
   where a part of the statement ahead of the body may raise (lr_quiet_ahead): its versions are may ones of LR_MAY_IN,
   as a bare def's behind `&&` there are (lr_nested_part), and its mixins carry the may (LrMixin.may). */
static void lr_nested_body(LrNested *n, int node, int e) {
  ElabRec *x = n->x;
  const NodeTable *nt = x->c->nt;
  int ci = elab_header_class(x->c, node, NULL, NULL), body = class_def_body(nt, node), cnt = 0, upto = 0;
  LrClass *kc = ci >= 0 ? lr_class(x->r, ci) : NULL;
  const int *par = comp_parent_map(x->c);
  int b = (int)(lr_nbody(x->r, node, 1) - x->r->nb);   /* (an index: the forms may make another body's entry) */
  x->r->nb[b].placed = x->r->nb[b].nf = 0; x->r->nb[b].h = -1;
  if (!kc || body < 0 || !par || x->r->nb[b].held || !lr_runs_up_to(nt, par, nt->count, node, x->r->st[e].node)) return;
  int one;
  const int *st = lr_body_stmts(nt, body, &cnt, &one);
  while (upto < cnt && !lr_body_leaves(nt, st[upto])) upto++;
  int sc = class_def_super(nt, node);
  if (sc >= 0 && !kc->has_sup) { kc->sup = lr_class_ref_at(x->c, sc, NULL); kc->sup_ref = sc; kc->has_sup = 1; }
  ElabRec y = *x;
  y.unplaced = 0; y.nbody = b + 1; y.body = 0; y.cur = e; y.cfc = ci; y.cfs = LR_FS_NONE;
  unsigned char vs = BVIS_PUBLIC;
  /* (the statements stand at e as the walk places them, for the lookups the forms make as they are recorded: an
     alias reads its original's visibility at its own point) */
  for (int i = 0; i < upto; i++)
    if (st[i] < x->r->n && x->r->at[st[i]] == -2) { x->r->at[st[i]] = e; x->r->bits[st[i]] = x->r->bits[node]; }
  /* (the facts first: the forms read them as they are recorded) */
  const LrStmt *s = &x->r->st[e];
  int rescued = nt_int(nt, s->node, "rescue_sure", 0) == PROG_RS_STARTS + 1;
  int opens = !s->skip && !s->unsure ? LR_NF_OPENS : 0, cut = rescued && !lr_quiet_ahead(nt, par, node, s->node);
  x->r->nb[b].f = x->r->nnbf;
  for (int i = 0; i < upto; i++) {
    int rs = cut ? PROG_RS_MAY : rescued ? prog_rescue_sure(nt, st[i]) : PROG_RS_SURE;
    x->r->nbf = lr_grow(x->r->nbf, &x->r->cnbf, x->r->nnbf, 1);
    x->r->nbf[x->r->nnbf++] = (unsigned char)(opens | (rs != PROG_RS_SURE ? LR_NF_PARTIAL : 0) | (rs == PROG_RS_MAY ? LR_NF_MAY : 0));
  }
  x->r->nb[b].nf = upto;
  for (int i = 0; i < upto; i++) {
    int in = !lr_alias_form(nt, st[i]) && (x->r->nbf[x->r->nb[b].f + i] & LR_NF_MAY);
    lr_body_stmt_forms(&y, ci, node, st, i, i + 1, &vs, 0, in ? LR_MAY_IN : x->r->st[e].may);
  }
  x->r->nb[b].placed = upto;
  x->r->nb[b].vs = vs;   /* (the visibility the rest of the body, lr_body_defs, goes on in) */
}
static int lr_nested_part(void *ud, int ch, ElabPos *q) {
  LrNested *n = ud;
  const NodeTable *nt = n->x->c->nt;
  NodeKind k = nt_kind(nt, ch);
  if (q->kind == EP_LIST || q->kind == EP_NEW || (q->bits & LR_LATE) || q->defer) return 0;
  /* a header in a value (`p((class K; 1; end))`): its class's first opening
     defines the constant, as a header statement's does (lr_record_stmt) */
  if ((nt_is_class_or_mod_kind(k)) && !q->may) { lr_nested_header(n->x, ch, q->e); lr_nested_body(n, ch, q->e); }
  if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_BlockNode ||
      k == NK_LambdaNode || k == NK_DefinedNode) return 0;
  /* q->may is a condition inside the statement (lr_record_stmt starts the
     walk with none): a part that may not run where its statement runs (the
     right side of `&&`) is a may version of LR_MAY_IN, which a later
     statement of the list has not run for that (lr_may_dominates) */
  int smay = n->x->r->st[q->e].may, may = q->may ? LR_MAY_IN : smay;
  lr_autoload(n->x, ch, n->fc, n->fs, q->may || smay || q->partial);
  lr_const_write(n->x->c, ch, q->e, n->fc, n->fs, q->may || smay || q->partial);
  if (k == NK_DefNode) { lr_def(n->x, ch, n->fc, n->fs, *n->vs, may); return 0; }
  if (k == NK_CallNode && lr_form_never_runs(n->x, ch, n->fc, n->fs)) {   /* (its operands are parts, as any call's) */
    if (!lr_main_protected(n->x, ch, n->fc, n->fs)) nt_node_set_int((NodeTable *)nt, ch, "form_raises", 1);
    return 1;
  }
  if (k == NK_CallNode && lr_nested_form(nt_str(nt, ch, "name"))) { lr_call(n->x, ch, n->fc, n->fs, n->vs, n->fnode, may, 1); return 0; }
  return 1;
}

/* A write of a global or of main's instance variable by statement e (in
   main's frame, a file's top level), on every path unless it may not run
   or may run partly (LrStmt.partial) */
static void lr_value_write(Compiler *c, int e) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const LrStmt *s = &r->st[e];
  int node = s->node, may = s->may || s->partial;
  NodeKind k = nt_kind(nt, node);
  switch (k) {
    case NK_GlobalVariableWriteNode: case NK_GlobalVariableOrWriteNode:   /* `$a = $b = v` writes both */
      for (int w = node; w >= 0 && (nt_kind(nt, w) == NK_GlobalVariableWriteNode || w == node); w = nt_ref(nt, w, "value")) {
        const char *gn = nt_str(nt, w, "name");
        int v = nt_ref(nt, w, "value");
        if (gn && *gn) lr_write(r, ELAB_GVAR, 0, gn + 1, node, lr_nil_value(nt, v), may || k == NK_GlobalVariableOrWriteNode);
      }
      break;
    case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: {
      int v = nt_ref(nt, node, "value");
      if (s->frame < 0) lr_write(r, ELAB_MAIN_IVAR, 0, nt_str(nt, node, "name"), node, lr_nil_value(nt, v), may || k == NK_InstanceVariableOrWriteNode);
      break;
    }
    default: break;
  }
}

/* An alias or undef statement's entries, on class side (cls, sg) */
static void lr_alias_undef(ElabRec *x, int node, int cls, int sg, int bvis, int may) {
  const NodeTable *nt = x->c->nt;
  int n = 0, nn = nt_ref(nt, node, "new_name"), on = nt_ref(nt, node, "old_name");
  if (nt_kind(nt, node) == NK_AliasMethodNode)
    lr_method(x, cls, sg, nn >= 0 ? vis_arg_name(nt, nn) : NULL, node, LR_ALIAS, bvis, may, on >= 0 ? vis_arg_name(nt, on) : NULL);
  const int *v = nt_kind(nt, node) == NK_UndefNode ? nt_arr(nt, node, "names", &n) : NULL;
  for (int i = 0; i < n; i++) lr_method(x, cls, sg, vis_arg_name(nt, v[i]), node, LR_UNDEF, bvis, may, NULL);
}

/* Drop registrations of calls that stay ordinary calls. A constant
   holding a non-module value (INST = Object.new) can only get here
   without a registration slot. */
static void lr_autoload_filter(Compiler *c) {
  const NodeTable *nt = c->nt;
  int m = 0;
  for (int k = 0; k < c->nautoloads; k++) {
    const AutoloadRegistration *a = &c->autoloads[k];
    int recv = nt_ref(nt, a->node, "receiver");
    c->auto_at[a->node] = 0;
    if (elab_autoload_shadow(c, a->node) != ELAB_NO) continue;
    if (a->slot || recv < 0 || nt_kind(nt, recv) == NK_SelfNode || !elab_value_not_module(c, recv))
      c->autoloads[m++] = *a;
  }
  c->nautoloads = m;
  for (int i = m - 1; i >= 0; i--) c->auto_at[c->autoloads[i].node] = i + 1;
}

static void lr_autoload(ElabRec *x, int node, int fc, int fs, int may) {
  const NodeTable *nt = x->c->nt;
  if (x->r->auto_pending) {
    const char *name = nt_kind(nt, node) == NK_CallNode ? nt_str(nt, node, "name") : NULL;
    if (node >= x->r->nauto_owner || !name || !is_autoload_name(name)) return;
    int sg, recv = nt_ref(nt, node, "receiver"), cls = lr_receiver(x, recv, fc, fs, &sg, 0);
    int owner = LR_AUTO_UNKNOWN;
    if (!sg && !x->r->st[x->cur].kept) {
      if (cls >= LR_MAIN) owner = cls + 2;
      else if (recv >= 0) {
        int core;
        lr_class_ref_at(x->c, recv, &core);
        if (core == CORE_OBJECT) owner = LR_AUTO_OBJECT;
      }
    }
    int *held = &x->r->auto_owner[node];
    *held = !*held || *held == owner ? owner : LR_AUTO_UNKNOWN;
    return;
  }
  int n; AutoloadRegistration *a = comp_autoloads(x->c, node, &n);
  if (!n) return;
  int recv = nt_ref(nt, node, "receiver");
  int owner = recv < 0 || nt_kind(nt, recv) == NK_SelfNode ?
    (fs == LR_FS_SCLASS ? lr_sg_const_owner(fc) : lr_const_owner(fc)) : lr_path_const_owner(x->c, node, recv);
  for (int k = 0; k < n; k++) {
    if (!owner) continue;
    LrHist *h = lr_hist(x->r, LR_KEY_AUTO, owner, a[k].name, 1);
    if (!h->n) a[k].first = 1;
    a[k].slot = (int)(h - x->r->hist) + 1;
    lr_version(x->r, LR_KEY_AUTO, owner, a[k].name, (LrDef){ .node = node, .kind = LR_WRITE, .may = (unsigned char)may, .scope = a[k].slot });
  }
}

/* What statement e defines or writes, in its frame */
static void lr_record_stmt(ElabRec *x, int e) {
  const NodeTable *nt = x->c->nt;
  LoadRecord *r = x->r;
  const LrStmt *s = &r->st[e];
  int node = s->node, f = s->frame, may = s->may, wmay = s->may || s->partial;
  int fc = f >= 0 ? x->fc[f] : LR_MAIN, fs = f >= 0 ? x->fs[f] : 0;
  unsigned char *vs = f >= 0 ? &x->vs[f] : &x->vmain[s->file];
  NodeKind k = nt_kind(nt, node);
  x->cur = e; x->cfc = fc; x->cfs = (unsigned char)fs;
  lr_frame(x, e);
  if ((k == NK_ClassNode || k == NK_ModuleNode || k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode ||
       k == NK_LocalVariableWriteNode) && x->fc[e] >= 0 && x->fc[e] != fc) {   /* a body the class runs */
    LrClass *kc = lr_class(r, x->fc[e]);
    int body = class_def_body(x->c->nt, node);
    int cp = nt_is_class_or_mod_kind(k) ? nt_ref(nt, node, "constant_path") : -1;
    /* the first opening defines its constant: in its entity's owner;
       where that is not known, in the lexical scope for a name, in the
       class the scope walk nested it in for a path. A builtin's reopening
       finds Object's constant and writes none, as in CRuby. */
    if (kc && !kc->nopen && !kc->vconst && cp >= 0 && !lr_header_builtin(r, node)) {
      int owner;
      elab_header_class(x->c, node, &owner, NULL);
      owner = owner >= LR_MAIN ? lr_const_owner(owner) : nt_kind(nt, cp) == NK_ConstantReadNode ?
        lr_const_scope_owner(x->c, e) : lr_const_owner(x->c->classes[x->fc[e]].enclosing_class);
      lr_write(r, ELAB_CONST, owner, lr_written_name(nt, cp), node, 0, may);
    }
    int sc = class_def_super(nt, node);
    if (kc && sc >= 0 && !kc->has_sup) { kc->sup = lr_class_ref_at(x->c, sc, NULL); kc->sup_ref = sc; kc->has_sup = 1; }
    if (kc) { kc->open = lr_grow(kc->open, &kc->copen, kc->nopen, sizeof *kc->open); kc->open[kc->nopen++] = (LrOpen){ node, body }; }
  }
  switch (k) {
    case NK_DefNode: lr_def(x, node, fc, fs, *vs, may); break;
    case NK_AliasMethodNode: case NK_UndefNode: {
      int sg, cls = lr_definee(fc, fs, &sg);
      lr_alias_undef(x, node, cls, sg, *vs, may);
      break;
    }
    case NK_CallNode: lr_call(x, node, fc, fs, vs, f >= 0 ? r->st[f].node : nt_root(nt, s->file), may, 0); break;
    default: lr_value_write(x->c, e); break;
  }
  lr_autoload(x, node, fc, fs, wmay);
  lr_const_write(x->c, node, e, fc, fs, wmay);   /* in its lexical scope, or its explicit owner's */
  /* ...and the definition forms in its parts (a form records its own; a
     file's root holds its statements, each one of its own) */
  int own = k == NK_ProgramNode || k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode ||
            k == NK_AliasMethodNode || k == NK_UndefNode ||
            (k == NK_CallNode && lr_nested_form(nt_str(nt, node, "name")) && !lr_form_never_runs(x, node, fc, fs));
  if (!own) {
    ElabPos at = { .e = e, .file = s->file, .top = s->top, .frame = f, .depth = s->depth, .rep = s->rep, .list = -1,
                   .may = 0, .partial = s->partial, .fmay = s->fmay, .fpartial = s->fpartial, .blk = s->blk,
                   .skip = s->skip, .unsure = s->unsure, .kind = EP_SPINE };
    LrNested n = { x, fc, fs, f >= 0 ? r->st[f].node : nt_root(nt, s->file), vs };
    elab_parts(x->c, node, &at, lr_nested_part, &n);
  }
}

/* A statement the registration's walk has recorded, which a row then
   rewrote into a write of a global (a body local a define_method's block
   captures, made a global as a class_eval text is grafted at the walk):
   its write recorded now, as the record records one. Under the
   registration's walk alone, for a statement already behind its frontier. */
void elab_rerecord_write(Compiler *c, int stmt) {
  LoadRecord *r = c->lrec;
  if (!r || !r->walk || r->recorded || stmt < 0 || stmt >= r->n) return;
  int e = r->at[stmt];
  if (e >= 0 && e < r->frontier && r->st[e].node == stmt) lr_value_write(c, e);
}
/* A write a pass adds to the load phase after the record (a mixin guard's
   flag): stmt, a statement the walk reaches, written to a global or to
   main's instance variable, recorded as the record records one */
void elab_record_write(Compiler *c, int stmt) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  elab_fresh(c);
  int e = stmt >= 0 && stmt < r->n ? r->at[stmt] : -1;
  if (e >= 0 && !(r->bits[stmt] & LR_LATE) && r->st[e].node == stmt) lr_value_write(c, e);
}

/* A history for each class registration has made so far: one the walk
   made (the record is made as the walk goes) */
static void lr_fit_classes(LoadRecord *r, Compiler *c) {
  if (c->nclasses + 1 <= r->ncls) return;
  r->cls = sp_xrealloc(r->cls, sizeof *r->cls * (size_t)(c->nclasses + 1));
  memset(r->cls + r->ncls, 0, sizeof *r->cls * (size_t)(c->nclasses + 1 - r->ncls));
  r->ncls = c->nclasses + 1;
}

/* The statements before n, in seq order, that are not recorded yet */
static void lr_record_upto(LoadRecord *r, int n) {
  ElabRec *x = r->rec;
  if (!x) return;
  Compiler *c = x->c;
  lr_fit_classes(r, c);   /* the classes the walk has made since */
  if (r->frontier >= n) return;
  if (n > x->cap) {
    x->cap = n * 2;
    x->fc = sp_xrealloc(x->fc, sizeof(int) * (size_t)x->cap);
    x->fs = sp_xrealloc(x->fs, (size_t)x->cap);
    x->vs = sp_xrealloc(x->vs, (size_t)x->cap);
  }
  while (r->frontier < n) lr_record_stmt(x, r->frontier++);
}

/* The histories dropped, for the record to be made again */
static void lr_record_drop(LoadRecord *r) {
  for (int i = 0; i < r->nhist; i++) {
    for (int j = 0; j < r->hist[i].n; j++) free((char *)r->hist[i].v[j].target);
    free(r->hist[i].name); free(r->hist[i].v);
  }
  for (int i = 0; i < r->ncls; i++) { free(r->cls[i].open); free(r->cls[i].mix); }
  for (int i = 0; i < r->nev; i++) free(r->ev[i].name);
  r->nev = 0;
  if (r->cls) memset(r->cls, 0, sizeof *r->cls * (size_t)r->ncls);
  for (int b = 0; r->hhead && b < r->nhbuckets; b++) r->hhead[b] = -1;
  r->nhist = 0; r->frontier = 0; r->nset = 0;
  r->slot_builds = -1;
  r->nentries = 0; r->indexed = r->opened = r->lated = -1;   /* the by-name index and the open and late bits are of the dropped histories */
  r->hgen++;
  r->anc.ready = 0;   /* (the mixins' duplicate answers are dropped with them) */
  free(r->surf); free(r->surf_at); r->surf = NULL; r->surf_at = NULL;
  free(r->bread); r->bread = NULL; r->nbread = 0;   /* (read through the dropped histories) */
  free(r->once); r->once = NULL; r->nonce = 0;
  r->npword = 0;   /* (the words are listed again as the statements are walked) */
  for (int b = 0; b < r->nnb; b++) { r->nb[b].placed = r->nb[b].nf = 0; r->nb[b].h = -1; }   /* (a body's held mark stays: lr_nested_hold) */
  r->nnbh = r->nnbf = 0;
}

static char *lr_dump_text(Compiler *c);
static void lr_check_walked(Compiler *c, const char *walked);
enum { LR_OWNERS_WALK = 1, LR_OWNERS_HELD = 2 };   /* lr_def_owners' checks */
static void lr_def_owners(Compiler *c, int check);
static void lr_later_settle(Compiler *c);
static void lr_early_settle(Compiler *c);
static void lr_block_cond_dms(Compiler *c);

/* The definitions of a body of class ci that the record holds with no
   point (a builder's block, a class body in a lambda or a block kept to
   run later), which no walk of the load phase records (lr_record_stmt
   records a placed body's): its own statements', as a placed body's are
   but at no point a query sees (LrDef.unplaced, L3), after the placed
   ones: a def, an alias or an undef, and a definition form called on self
   (attrs, visibility, define_method, mixins, the arguments of one call
   last first as lr_call has them). In a body around it (lr_body_around: a
   method's, a lambda's, a block's) a def is a version with that body's
   extent (LrDef.body), the one kind of entry the call plan answers as a
   body's version; every other kind stays unplaced, its answer from the
   start, until the plan answers it (lr_method). fnode: the body's node.
   No condition stands between them and the body (LrMixin.cond); one
   inside a branch of the body is no statement of it, and is not
   recorded. */
/* The forms of the class body statements st[from..to): a def, an alias or an undef, a definition form called on
   self, each recorded as x holds it: unplaced, or placed at the statement x stands at (lr_nested_body), where a
   form is a statement's own (nested 0) as a top-level body's are. vs is the body's visibility so far. */
static void lr_body_stmt_forms(ElabRec *x, int ci, int fnode, const int *st, int from, int to, unsigned char *vs, int nested, int may) {
  const NodeTable *nt = x->c->nt;
  for (int i = from; i < to; i++) {
    NodeKind k = nt_kind(nt, st[i]);
    int recv = k == NK_CallNode ? nt_ref(nt, st[i], "receiver") : -1;
    if (k == NK_DefNode) lr_def(x, st[i], ci, LR_FS_NONE, *vs, may);
    else if (k == NK_AliasMethodNode || k == NK_UndefNode) lr_alias_undef(x, st[i], ci, 0, *vs, may);
    else if (k == NK_CallNode && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)) lr_call(x, st[i], ci, LR_FS_NONE, vs, fnode, may, nested);
  }
}
/* The statements of class body `body`, in *n */
static const int *lr_body_stmts(const NodeTable *nt, int body, int *n, int *one) {
  *n = 0;
  if (nt_kind(nt, body) != NK_StatementsNode) { *n = 1; *one = body; return one; }
  return nt_arr(nt, body, "body", n);
}
static void lr_body_defs(Compiler *c, int ci, int body, int fnode) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const int *par = lr_par(c, 0);
  ElabRec x = { c, r, .unplaced = 1, .body = lr_body_around(nt, par, r->n, fnode) };
  if (x.body < 0) x.body = 0;
  unsigned char vs = BVIS_PUBLIC;
  const struct LrNbody *nb = lr_nbody(r, fnode, 0);
  int n, from = nb ? nb->placed : 0;
  int one;
  const int *st = lr_body_stmts(nt, body, &n, &one);
  /* (the statements a body in a value placed at its statement, lr_nested_body, are recorded: the rest follow them,
     in the visibility they left) */
  if (from) vs = nb->vs;
  lr_body_stmt_forms(&x, ci, fnode, st, from, n, &vs, 1, 0);
}
/* Does def node d run whenever the body around it does (lr_body_around),
   once the body gets past its start: a statement of the body's own list (in
   parentheses, the argument of a call, `private def m`, or a statement of
   a `class << self` body there), after no
   statement of it, argument before it or receiver of its call that may
   leave the body early (a return, a break, a next, a throw)? A def under a
   condition, in a rescued begin, in a block of its own or after an early
   exit may not run with it. */
static int lr_jumps(const NodeTable *nt, int node);
static int lr_runs_with_body(const NodeTable *nt, const int *par, int n, int d, int body) {
  for (int v = d, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
    if (p == body) return 1;
    NodeKind k = nt_kind(nt, p);
    if (k == NK_StatementsNode) {
      int m = 0;
      const int *st = nt_arr(nt, p, "body", &m);
      for (int i = 0; i < m && st[i] != v; i++) if (lr_jumps(nt, st[i])) return 0;
    }
    else if (k == NK_ArgumentsNode) {
      /* (the arguments before it run first) */
      int m = 0;
      const int *av = nt_arr(nt, p, "arguments", &m);
      for (int i = 0; i < m && av[i] != v; i++) if (lr_jumps(nt, av[i])) return 0;
      if (par[p] < 0 || nt_kind(nt, par[p]) != NK_CallNode || nt_safe_nav(nt, par[p])) return 0;
    }
    /* (the receiver runs before the arguments) */
    else if (k == NK_CallNode && nt_ref(nt, p, "arguments") == v) { if (lr_jumps(nt, nt_ref(nt, p, "receiver"))) return 0; }
    /* (a `class << self` body runs whenever its statement does) */
    else if (k == NK_SingletonClassNode) { if (nt_ref(nt, p, "body") != v || nt_kind(nt, nt_ref(nt, p, "expression")) != NK_SelfNode) return 0; }
    else if (k != NK_ParenthesesNode) return 0;
  }
  return 0;
}
/* See analyze.h */
int elab_runs_with_body(Compiler *c, int node, int body) {
  LoadRecord *r = elab_fresh(c);
  const int *par = r->recorded ? lr_par(c, 0) : NULL;
  return par && node >= 0 && node < r->n && body >= 0 && lr_runs_with_body(c->nt, par, r->n, node, body);
}
/* May node leave the body it is in early: does it hold a return, break,
   next, redo, retry or a throw outside any def or lambda of its own? */
static int lr_jumps(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_ReturnNode || k == NK_BreakNode || k == NK_NextNode || k == NK_RedoNode || k == NK_RetryNode ||
      (k == NK_CallNode && is_throw_name(nt_str(nt, node, "name")))) return 1;
  if (k == NK_DefNode || k == NK_LambdaNode) return 0;
  for (int i = 0, nr = nt_num_refs(nt, node); i < nr; i++) if (lr_jumps(nt, nt_ref_at(nt, node, i))) return 1;
  for (int i = 0, na = nt_num_arrs(nt, node); i < na; i++) {
    int m = 0;
    const int *ids = nt_arr_at(nt, node, i, &m);
    for (int j = 0; j < m; j++) if (lr_jumps(nt, ids[j])) return 1;
  }
  return 0;
}

/* The versions bodies make (LrDef.body): each keyword def with no point,
   in a method's body, a lambda, a block or an END, is a version of the
   history it writes (lr_body_target), recorded after the placed ones and
   after the class bodies with no point (lr_body_defs), with the extent of
   the innermost body around it (lr_version_order): from the first
   statement that body may run on, as CRuby defines it each time the body
   runs; under a condition of the body (may) where it does not run whenever
   the body does (lr_runs_with_body). Its visibility is public, as CRuby's
   is in a method body (a bare `private` there changes nothing), but where a
   visibility word takes the def as its argument (`private def m`). A
   visibility word with names (lr_body_word) is a visibility entry of each
   name's history the same way, in the order the body runs them (the
   nodes', which lr_last_before reads). */
static int lr_hist_has_node(LoadRecord *r, int cls, const char *name, int node);
static const char *lr_event_hook(LrKind kind, int sg);
static int lr_hook_call(Compiler *c, int like, int recv, const char *hook, int arg, const char *argname);
static int lr_made(NodeTable *nt, int like, const char *ty);
/* The hook CRuby calls each time a body runs def, where the
   program defines it: singleton_method_added on the object def's receiver
   names (`def self.m`, `def K.m`, class cls), where the record holds a
   version of it on cls's chain, as a call after def in its statement
   list (event_hook: the call plan answers it against the hook's versions,
   the core's no-op where none is live). Made once (body_hook). The def's
   value stays the list's where it is its last statement: the def's name
   follows the call (`:m`), as a def's value is. A def with no receiver,
   or that is no statement of a list, calls none: a gap. */
static int lr_chain_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap);
static void lr_body_hook(Compiler *c, const int *par, int def, int cls, int sg) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *hook = lr_event_hook(LR_DEF, sg);
  ElabVersion hv[1];
  if (!hook || !lr_named(c, hook) || lr_chain_versions(c, cls, 1, hook, hv, 1) == 0) return;   /* (no hook on the target's chain: the core's) */
  int rv = nt_ref(nt, def, "receiver"), k = rv >= 0 ? nt_def_receiver(nt, rv) : -1, list = par[def], bn = 0, j = 0;
  if (k < 0 || list < 0 || nt_kind(nt, list) != NK_StatementsNode || nt_int(nt, def, "body_hook", 0)) return;
  const int *bb = nt_arr(nt, list, "body", &bn);
  while (j < bn && bb[j] != def) j++;
  if (j == bn) return;
  int made = nt->count, tail = j == bn - 1, recv = nt_kind(nt, k) == NK_SelfNode ? lr_made(nt, def, "SelfNode") : nt_clone_subtree(nt, k);
  int *out = malloc(sizeof(int) * (size_t)(bn + 1 + tail));
  if (!out || recv < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  int call = lr_hook_call(c, def, recv, hook, 0, nt_str(nt, def, "name"));
  nt_pass_flag_set(nt, call, NT_PF_EVENT_HOOK);
  nt_node_set_int(nt, call, "body_hook", 1);
  nt_node_set_int(nt, def, "body_hook", 1);
  memcpy(out, bb, sizeof(int) * (size_t)(j + 1));
  out[j + 1] = call;
  memcpy(out + j + 2, bb + j + 1, sizeof(int) * (size_t)(bn - j - 1));
  if (tail) {
    out[bn + 1] = lr_made(nt, def, "SymbolNode");
    nt_node_set_str(nt, out[bn + 1], "value", nt_str(nt, def, "name"));
  }
  nt_node_set_arr(nt, list, "body", out, bn + 1 + tail);
  free(out);
  comp_stamp_nodes_from(c, made, def);   /* (the scope def stands in: the walk registered it) */
}
/* ...the body around a def or word node id the record makes a body's version of (lr_body_def_version), and the
   class and side it acts on (lr_body_target); 0 for none */
static int lr_body_version_of(Compiler *c, const int *par, int id, int *body, int *cls, int *sg) {
  LoadRecord *r = c->lrec;
  *body = r->at[id] >= 0 && (r->bits[id] & LR_LATE) ? lr_body_around(c->nt, par, r->n, id) : -1;
  return *body >= 0 && lr_body_target(c, par, r->n, id, 0, cls, sg) && lr_body_def_version(c, par, r->n, id, *sg);
}
static void lr_body_versions(Compiler *c) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const int *par = lr_par(c, 0);
  int nh = 0;
  int *hooked = sp_xmalloc(sizeof(int) * (size_t)(2 * nt->count + 1));
  for (int id = 0; id < r->n; id++) {
    int word = lr_body_word(nt, id), call = lr_body_call(c, id), body, cls, sg;
    char b[ELAB_FORM_NAME_CAP];
    if ((nt_kind(nt, id) != NK_DefNode && !word && call < 0) || !lr_body_version_of(c, par, id, &body, &cls, &sg)) continue;
    const char *nm = call >= 0 ? elab_call_form_name(nt, id, 0, b, sizeof b, NULL) : word ? lr_word_name(nt, id, 0, 1) : nt_str(nt, id, "name");
    const LrHist *h = lr_hist(r, cls, sg, nm, 0);
    int have = 0;
    for (int j = 0; h && j < h->n && !have; j++) have = h->v[j].node == id;
    ElabRec x = { c, r, .unplaced = 1, .body = body };
    /* (a definer call: each name it defines, public, as in a method body; a define_singleton_method's on the
       class side) */
    for (int k = 0, wr = 0; call >= 0 && !have && (nm = elab_call_form_name(nt, id, k, b, sizeof b, &wr)); k++)
      lr_method(&x, cls, sg, nm, id, call == LR_DEFINE_METHOD ? LR_DEFINE_METHOD : wr ? LR_WRITER : LR_READER,
                BVIS_PUBLIC, !lr_runs_with_body(nt, par, r->n, id, body), NULL);
    if (call >= 0) continue;
    if (word) {   /* (have: a class body's own statement, lr_body_defs; the defs it takes, after their versions, below) */
      /* (the names as far as the word reaches, module_function's private only where it copies none: lr_word_reach) */
      int mfc, mfr = lr_word_reach(c, id, cls, sg, &mfc, NULL);
      for (int k = 0; !have && k < mfr && lr_word_name(nt, id, k, 0); k++)
        lr_method(&x, cls, sg, lr_word_name(nt, id, k, 0), id, LR_VIS, mfc ? word : BVIS_PRIVATE, !lr_runs_with_body(nt, par, r->n, id, body), NULL);
      continue;
    }
    if (!have) {   /* (else a class body's own statement: lr_body_defs, whose hook the body still owes) */
      lr_method(&x, cls, sg, nt_str(nt, id, "name"), id, LR_DEF, lr_body_def_vis(c, par, r->n, id, sg), !lr_runs_with_body(nt, par, r->n, id, body), NULL);
      /* (a class-method word that takes the def, `private_class_method def self.m`, runs once its argument has:
         its visibility after the def's version) */
      int a = par[id], w = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1, wb, wc, ws;
      ElabRec y = { c, r, .unplaced = 1 };
      if (w >= 0 && lr_body_word(nt, w) && lr_body_word_cside(nt, w) && lr_body_version_of(c, par, w, &wb, &wc, &ws))
        y.body = wb, lr_method(&y, wc, ws, nt_str(nt, id, "name"), w, LR_VIS, lr_body_word(nt, w), !lr_runs_with_body(nt, par, r->n, w, wb), NULL);
    }
    if (sg) { hooked[nh++] = id; hooked[nh++] = cls; }
  }
  for (int i = 0; i < nh; i += 2) lr_body_hook(c, par, hooked[i], hooked[i + 1], 1);   /* (after the walk over the defs: it adds nodes) */
  free(hooked);
}

/* Each def the record answered held for (lr_body_held, its first answer
   kept) against the answer the finished record gives, and recorded as a
   body version: a held def that is not, or a kept yes the record now
   answers no to, is an input the first answer read before it was final.
   A kept no the record now answers yes to is the walk's (a class it had
   not reached), which lr_body_held keeps on purpose. */
static void lr_check_held(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  LrCheck *f = lr_family(r, "body held");
  for (int i = 0; i < r->nhist; i++) {
    if (r->hist[i].a != LR_KEY_HELD || !r->hist[i].n || !r->hist[i].v[r->hist[i].n - 1].vis) continue;
    /* (the history it writes, by its receiver or its frame (lr_body_target): a def's name's, a word's first
       literal name's; a word with only defs writes none of its own) */
    int def = r->hist[i].b, found = 0, now, cls, sg;
    const int *par = lr_par(c, 1);
    char b[ELAB_FORM_NAME_CAP];
    const char *nm = nt_kind(nt, def) == NK_DefNode ? nt_str(nt, def, "name") : lr_body_call(c, def) >= 0 ? elab_call_form_name(nt, def, 0, b, sizeof b, NULL) : lr_word_name(nt, def, 0, 1);
    const LrHist *h = nm && lr_body_target(c, par, r->n, def, 0, &cls, &sg) ? lr_hist(r, cls, sg, nm, 0) : NULL;
    for (int j = 0; h && j < h->n; j++) found |= h->v[j].node == def && h->v[j].body;
    found |= !nm;
    f->asked++;
    if ((now = lr_body_holds(c, def)) && found) continue;
    f->differ++;
    if (r->shown++ >= LR_CHECK_SHOW) continue;
    char d[96];
    lr_node_desc(c, def, d, sizeof d);
    fprintf(stderr, "spinel-elab-check: body held def=%s recorded=%d now=%d\n", d, found, now);
  }
}

/* The method table a visibility word names (lr_unplaced_words): its
   receiver's (`Object.send(:private, :m)`), else that of the class or
   module body it is written in, main's outside every one; below LR_MAIN
   for a singleton class body's, or a receiver the record holds no class
   of */
static int lr_word_table(Compiler *c, const int *par, int n, int node) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, node, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return lr_class_ref_at(c, recv, NULL);
  for (int p = node < n ? par[node] : -1; p >= 0 && p < n; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_or_mod_kind(k)) return elab_header_class(c, p, NULL, NULL);
    if (k == NK_SingletonClassNode) return LR_UNKNOWN_CLASS;
  }
  return LR_MAIN;
}
static int lr_hist_has_node(LoadRecord *r, int cls, const char *name, int node) {
  const LrHist *h = lr_hist(r, cls, 0, name, 0);
  for (int i = 0; h && i < h->n; i++)
    if (h->v[i].node == node) return 1;
  return 0;
}
/* The visibility words of the program no walk records: one in a body
   that runs later than its statement (at_exit's, END's, a Proc's or a
   lambda's, a thread's, a trap's, a method's), and one sent
   (`send(:public, :m)`) that no walk records as the word (lr_call's
   placed one, vis_word_call) wherever it stands. CRuby runs such a word at a
   time the record does not order (the program may exit before an
   at_exit body, or run it early at an `exit`), so the record holds it at
   no point a query sees, nor as the load ends (LR_UNPLACED_LATER), on the
   table it names (lr_word_table): the arms that read a version's
   visibility then know there is a change they cannot place
   (lr_version_vis). */
static void lr_unplaced_words(Compiler *c) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const int *par = lr_par(c, 0);
  ElabRec x = { c, r, .unplaced = LR_UNPLACED_LATER };
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = id < r->n ? nt_str(nt, id, "name") : NULL;
    int skip = 0, an = nm ? nt_ref(nt, id, "arguments") : -1, ac = 0;
    const char *sent = nm && is_send_family(nm) ? call_sent_name(nt, id, &skip) : NULL;
    int bvis = visibility_of_name(sent ? sent : nm), cls = bvis ? lr_word_table(c, par, r->n, id) : LR_UNKNOWN_CLASS;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
    /* (asked of each body word a late body holds, whatever its table, so the readers find it kept: elab_body_word) */
    int held = id < r->n && (r->bits[id] & LR_LATE) && lr_body_word(nt, id) && lr_body_held(c, id);
    if (cls < LR_MAIN || (!sent && !(r->bits[id] & LR_LATE)) || held) continue;   /* (a body's version: lr_body_versions) */
    /* (the names as far as the word reaches, module_function's private only where it copies none: lr_word_reach; a
       singleton class body's word has no table here, lr_word_table, so its self is the instance side: sg 0) */
    int mfc, mfr = lr_word_reach(c, id, cls, 0, &mfc, NULL), nk = 0;
    if (mfr == LR_MF_INERT) continue;
    if (!mfc) bvis = BVIS_PRIVATE;
    for (int i = skip; i < ac; i++) {
      int en = 1;
      const int *ev = nt_kind(nt, av[i]) == NK_ArrayNode ? nt_arr(nt, av[i], "elements", &en) : &av[i];
      for (int k = 0; k < en && nk++ < mfr; k++) {
        const char *w = vis_arg_name(nt, ev[k]);
        if (w && !lr_hist_has_node(r, cls, w, id)) lr_method(&x, cls, 0, w, id, LR_VIS, bvis, 1, NULL);
      }
    }
  }
}

/* A class or module body that is no statement of the load phase: one in
   a lambda or in a block kept to run later (`l = -> { class G; private
   :foo; end }`), or in an expression. It runs when the program runs that
   code, at no point the record orders, but it is its class's body all the
   same, as early as it can run: from the statement that makes the lambda
   or block (elab_point_from), after the bodies whose statements run
   before that one. A body the record cannot order against those is
   placed after them. */
static void lr_record_unplaced(Compiler *c) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  lr_fit_classes(r, c);
  /* Deferred writes have no load point, but may complete before any read.
     Reuse the write forms and lexical owners of the placed histories. */
  int nk = 0;
  const NodeKind *kinds = elab_const_write_kinds(&nk);
  for (int k = 0; k <= nk; k++) {
    NodeKind kind = k < nk ? kinds[k] : NK_CallNode;
    NT_FOREACH_KIND(nt, kind, id) {
      if (id >= r->n || !(r->bits[id] & LR_LATE)) continue;
      if (kind == NK_CallNode && !is_const_set_name(nt_str(nt, id, "name"))) continue;
      lr_const_write(c, id, r->at[id], LR_UNKNOWN_CLASS, LR_FS_NONE, 1);
    }
  }
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++)
    NT_FOREACH_KIND(nt, dk[dh], id) {
      if (!class_def_opens_frame(nt, id)) continue;
      int e = id < r->n ? r->at[id] : -1, ci = elab_header_class(c, id, NULL, NULL);
      if ((e >= 0 && r->st[e].node == id) || ci < 0) continue;
      LrClass *kc = lr_class(r, ci);
      int have = !kc;
      for (int i = 0; !have && i < kc->nopen; i++) have = kc->open[i].node == id;
      if (have) continue;
      kc->open = lr_grow(kc->open, &kc->copen, kc->nopen, sizeof *kc->open);
      int at = kc->nopen;
      while (at > 0) {
        int o = kc->open[at - 1].node, eo = o < r->n ? r->at[o] : -1;
        if (e < 0 || eo < 0 || r->st[eo].region != r->st[e].region || eo <= e) break;
        at--;
      }
      memmove(kc->open + at + 1, kc->open + at, sizeof *kc->open * (size_t)(kc->nopen - at));
      kc->open[at] = (LrOpen){ id, class_def_body(nt, id) };
      kc->nopen++;
      if (class_def_body(nt, id) >= 0) lr_body_defs(c, ci, class_def_body(nt, id), id);
    }
  /* a record builder's block (`k = Struct.new(:a) do ... end`) that is no
     statement of the load phase (one in a method's body, in an expression):
     its class's body all the same, after the ones that have a point */
  for (int ci = 0; ci < c->nclasses; ci++) {
    int d = c->classes[ci].def_node;
    NodeKind k = d >= 0 ? nt_kind(nt, d) : NK_NilNode;
    int body = k == NK_ConstantWriteNode || k == NK_LocalVariableWriteNode ? class_def_body(nt, d) : -1;
    LrClass *kc = body >= 0 ? lr_class(r, ci) : NULL;
    int have = !kc;
    for (int i = 0; !have && i < kc->nopen; i++) have = kc->open[i].body == body;
    if (have) continue;
    kc->open = lr_grow(kc->open, &kc->copen, kc->nopen, sizeof *kc->open);
    kc->open[kc->nopen++] = (LrOpen){ d, body };
    lr_body_defs(c, ci, body, d);
  }
  lr_body_versions(c);
  lr_unplaced_words(c);
}

/* The words the walk made entries of that stop short of their names, asked again of the finished record, where every
   method body has an extent: the name a word's reach ended at, one only a method's body makes, may be present (the body
   surely ran ahead of the word), absent (it runs after) or unknown (lr_body_state). A reach that now passes names the walk
   stopped at un-cuts their entries, the word has changed them; where it ends at a name that is absent, the entries
   from there on keep the visibility they had (lr_word_end_missing), as at the walk; where it ends at one the record cannot
   tell, as the word names them */
static void lr_run_points(Compiler *c);
/* ...an element of a word with its name, ordered by name and then by place (so the elements naming one method are together, in order) */
struct LrElemName { const char *nm; int k; };
static int lr_elem_cmp(const void *a, const void *b) {
  const struct LrElemName *x = a, *y = b;
  int d = !x->nm || !y->nm ? (x->nm != NULL) - (y->nm != NULL) : strcmp(x->nm, y->nm);
  return d ? d : x->k < y->k ? -1 : x->k > y->k;
}
static void lr_words_refine(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (!r->npword) return;
  lr_run_points(c);
  int changed = 0;
  for (int w = 0; w < r->npword; w++) {
    struct LrPWord pw = r->pword[w];
    int ne = elab_word_elems(nt, pw.node);
    int whole = pw.reach == INT_MAX;   /* (a word that runs whole: it has a reach only where a name's cells decide) */
    if (pw.reach >= ne && !whole) continue;   /* (the walk's reach took every name: no entry is cut, nothing to ask again) */
    int copies, gate, now = lr_word_reach(c, pw.node, pw.cls, pw.sg, &copies, &gate);
    if (now == INT_MAX) continue;
    if (whole) pw.reach = 0;
    if (now < pw.reach) now = pw.reach;   /* (a name the walk saw present stays so: the finished record only adds what bodies made) */
    /* (also where the reach is as the walk's: the entries from its end on keep the visibility they had where the end is missing
       by the finished record, a superclass's or a module's body that defines it after the word among the names it may not know) */
    int past = lr_word_end_missing(c, pw.node, pw.cls, pw.sg, now), from = pw.reach;
    LoadPoint wp = elab_point_of(c, pw.node);
    /* (the elements once, as elab_word_elem counts them; a name given twice has an entry for each, in order) */
    const char **nms = sp_xmalloc(sizeof *nms * (size_t)ne);
    struct LrElemName *ord = sp_xmalloc(sizeof *ord * (size_t)ne);
    int *rank = sp_xmalloc(sizeof *rank * (size_t)ne), *dnode = sp_xmalloc(sizeof *dnode * (size_t)ne);
    int skip, ac, arr, k = 0;
    const int *av = lr_word_operands(nt, pw.node, &skip, &ac, &arr);
    for (int i = skip; i < ac; i++) {
      int en = 1;
      const int *ev = arr ? nt_arr(nt, av[i], "elements", &en) : &av[i];
      for (int e = 0; e < en && k < ne; e++, k++) {
        dnode[k] = nt_kind(nt, ev[e]) == NK_DefNode ? ev[e] : -1;
        nms[k] = dnode[k] >= 0 ? "" : vis_arg_name(nt, ev[e]);   /* (a def: no name here; a computed one: NULL) */
      }
    }
    for (int q = 0; q < ne; q++) ord[q] = (struct LrElemName){ nms[q], q };
    qsort(ord, (size_t)ne, sizeof *ord, lr_elem_cmp);
    for (int q = 0, run = 0; q < ne; q++) {   /* (rank: how many elements ahead of it name the same) */
      run = q && ord[q].nm && ord[q - 1].nm && !strcmp(ord[q].nm, ord[q - 1].nm) ? run + 1 : 0;
      rank[ord[q].k] = run;
    }
    for (k = gate < INT_MAX ? 0 : from; k < ne; k++) {   /* (a word with a gate writes the cells of the names ahead of it too as it runs, in its order) */
      const char *nm = nms[k];
      if (!nm) break;   /* (a computed name ends the names) */
      if (!*nm) {   /* (a def an instance word takes: its entry is the def's, with its section's visibility where the word stopped short; the word reaches it now) */
        const LrHist *dh = k < now && !pw.cside && nt_ref(nt, dnode[k], "receiver") < 0 ? lr_hist(r, pw.cls, pw.sg, nt_str(nt, dnode[k], "name"), 0) : NULL;
        for (int q = 0; dh && q < dh->n; q++) {
          LrDef *v = (LrDef *)&dh->v[q];
          if (v->node != dnode[k] || v->kind != LR_DEF || v->vis == lr_vis(pw.vis)) continue;
          v->vis = (unsigned char)lr_vis(pw.vis);
          changed = 1;
        }
        continue;
      }
      const LrHist *h = lr_hist(r, pw.cls, pw.side, nm, 0);
      for (int q = 0, seen = 0; h && q < h->n; q++) {
        LrDef *v = (LrDef *)&h->v[q];
        if (v->node != pw.node || v->kind != LR_VIS || seen++ != rank[k]) continue;
        unsigned char was = v->vis, cut = v->cut, may = v->may;
        v->cut = k >= now;
        /* (from the first name the run's cells decide to the end of the reach, the word changes a name where the names ahead of it
           are present: its entry is the run's to tell, as a word's under a condition is; the word's cells are written as it runs) */
        unsigned char gated = v->gate;
        int tell = k >= gate && k < now;
        v->gate = gate < INT_MAX && k < now;
        if (tell) v->may = v->may ? v->may : LR_MAY_GATE;
        else if (v->may == LR_MAY_GATE) v->may = 0;
        if (k < now) v->vis = (unsigned char)lr_vis(pw.vis);
        else if (past) {
          int pv = lr_vis_at(c, pw.cls, nm, pw.side, wp);
          v->vis = (unsigned char)(pv >= 0 ? pv : SP_VIS_PUBLIC);   /* (no method of the name yet: one a body makes later is public) */
        }
        else v->vis = (unsigned char)lr_vis(pw.vis);
        changed |= was != v->vis || cut != v->cut || may != v->may || gated != v->gate;
      }
    }
    /* (the reach ends at a name an entry no body makes may have made too, a def under a condition the run time decides: whether the
       word reaches past it is then no fact of the record's, and the bodies' versions of the name stay the definitions the record
       cannot follow, as before they were ordered: the calls that reach them keep the refusal they have) */
    int other = 0;
    if (now < ne && nms[now] && *nms[now] && lr_body_state(c, pw.cls, pw.sg, nms[now], wp, &other) != 2 && other) {
      ElabVersion ev[LR_BODY_VERSIONS];
      int nv = lr_chain_versions(c, pw.cls, pw.sg, nms[now], ev, LR_BODY_VERSIONS);
      for (int i = 0; i < nv; i++)
        if (ev[i].v->body) ((LrDef *)ev[i].v)->absent = 1, changed = 1;
    }
    free(nms); free(ord); free(rank); free(dnode);
  }
  if (changed) lr_entries_changed(r);   /* (the by-name index, the late bits and the surface count the entries as they were) */
}

static int lr_nested_hold(Compiler *c);
/* The record dropped and made again over the walked statements */
static void lr_record_again(ElabRec *x) {
  LoadRecord *r = x->r;
  r->recorded = 0;
  lr_record_drop(r);
  if (r->auto_pending) {
    for (int i = 0; i < r->nauto_forms; i++) r->auto_forms[i] &= LR_AUTO_FORM;
    memset(r->auto_owner, 0, (size_t)r->nauto_owner * sizeof *r->auto_owner);
  }
  for (int i = 0; i < x->c->nautoloads; i++) {
    x->c->autoloads[i].slot = 0;
    x->c->autoloads[i].first = 0;
  }
  for (int f = 0; f < nt_nroots(x->c->nt); f++) x->vmain[f] = BVIS_PRIVATE;
  lr_record_upto(r, r->nst);
  lr_settle_regions(x->c);
  lr_later_settle(x->c);
  lr_record_unplaced(x->c);
  r->recorded = 1;
  lr_early_settle(x->c);
  lr_words_refine(x->c);
}

/* The method scope each named module_function copy copies: that of the def
   or define_method live where `module_function :n` stands, followed through
   the aliases to the one each captured (a bare copy took its def's scope as
   lr_method recorded it). Each step asks at an alias's own point, where only
   a version recorded before it is live, so the chain ends. Asked once the
   record is made, since what is live at a point depends on the entries after
   it; a copy of a method with no scope (an attribute, a method a mixin
   brought) keeps none. */
static const LrDef *lr_alias_origin(Compiler *c, int cls, const LrDef *v);
static int lr_body_copy_scope(Compiler *c, int cls, const LrDef *v);
static int lr_ext_around(const LoadRecord *r, const NodeTable *nt, const int *par, int n, int node);
static void lr_run_points(Compiler *c);
static int lr_span(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w, const LrDef **out, int cap, int *idle, int every);
static void lr_copy_scopes(Compiler *c) {
  LoadRecord *r = c->lrec;
  /* (a history is read by its index i, not held: an ask below may make a history, growing r->hist; the entries of
     history i, which no ask here appends to, stay where they are) */
  for (int i = 0; i < r->nhist; i++) {
    if (r->hist[i].a < LR_MAIN || !r->hist[i].b) continue;
    for (int j = 0; j < r->hist[i].n; j++) {
      LrDef *v = &r->hist[i].v[j];
      if (v->kind != LR_COPY || v->scope > 0 || !v->target) continue;
      if (v->body) { v->scope = lr_body_copy_scope(c, r->hist[i].a, v); continue; }
      const LrDef *d = lr_alias_origin(c, r->hist[i].a, v);
      if (d) v->scope = d->scope;
    }
  }
}
/* ...may one of the statements stmts[from..to) of a body, run, make a def of name (lr_node_defines, which counts a def of
   the watched name as defining): one a call there reaches, or a call it cannot follow? A def made at a point of the
   load cannot run again between a body's def and its word, so only these may. The ask keeps its answers under its own
   memo keys (lr_body_defines), which a plain ask neither reads nor writes */
static int lr_between_redefines(Compiler *c, const char *name, const int *stmts, int from, int to) {
  LoadRecord *r = c->lrec;
  size_t n = strlen(name) + 3;
  int may = 0;
  for (int k = 0; k < 2; k++) {
    r->watch_key[k] = sp_xmalloc(n);
    snprintf(r->watch_key[k], n, "%s%s", k ? "d:" : "w:", name);
  }
  r->watch = name;
  for (int i = from; i < to && !may; i++)   /* (a def of another name runs nothing where it stands) */
    may = nt_kind(c->nt, stmts[i]) != NK_DefNode && lr_node_defines(c, stmts[i], 0, 0) == LR_OPAQUE_DEFINES;
  r->watch = NULL;
  free(r->watch_key[0]); free(r->watch_key[1]);
  r->watch_key[0] = r->watch_key[1] = NULL;
  return may;
}
/* ...a body's copy's (LrDef.body): the def CRuby's module_function finds where the word runs, the last def of the
   name ahead of the word in the statement list that holds it, unless a statement between them may run another body's def
   of the name (lr_between_redefines: then the live one, as below), else the one def of cls's instance history live at
   the word's run points: at the one statement a body that runs once runs on (LrExt.from), else over each stretch of
   the body's window (elab_call_window, lr_span's every); none where they may meet two or more, or no def: the copy
   then has no one body, which mf_copy_entries refuses */
static int lr_body_copy_scope(Compiler *c, int cls, const LrDef *v) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const int *par = lr_par(c, 0);
  int st = v->node, bn = 0, sc = 0, nd = 0;
  while (st >= 0 && st < c->lrec->n && par[st] >= 0 && nt_kind(nt, par[st]) != NK_StatementsNode) st = par[st];
  const int *bb = st >= 0 && par[st] >= 0 ? nt_arr(nt, par[st], "body", &bn) : NULL;
  int from = 0, upto = 0;
  while (upto < bn && bb[upto] != st) upto++;
  for (int j = 0; j < upto; j++)
    if (nt_kind(nt, bb[j]) == NK_DefNode && nt_ref(nt, bb[j], "receiver") < 0 && sp_streq(nt_str(nt, bb[j], "name"), v->target))
      sc = lr_def_scope(c->lrec, bb[j]), from = j + 1;
  if (sc && !lr_between_redefines(c, v->target, bb, from, upto)) return sc;
  sc = 0;
  ElabWindow w;
  const LrDef *d[2] = { NULL, NULL };
  lr_run_points(c);
  int o = lr_ext_around(r, nt, par, r->n, v->node);
  const LrExt *e = o >= 0 ? &r->ext[o] : NULL;
  if (e && e->count == LR_CNT_ONCE && e->from >= 0 && e->from < LR_POST && e->from < r->nst)
    nd = elab_method_at(c, cls, v->target, 0, (LoadPoint){ r->st[e->from].region, e->from, -1 }, &d[0]) == ELAB_YES;
  else if (elab_call_window(c, v->node, &w) == ELAB_YES && !w.never)
    nd = lr_span(c, cls, v->target, 0, &w, d, 2, NULL, 1);
  return nd == 1 && d[0] && d[0]->kind == LR_DEF ? d[0]->scope : 0;
}
/* The def or define_method the original name of copy or alias v of class cls's (its instance side) names where v
   runs, followed through the aliases it reaches, each asked at its own point; NULL for none (an attribute, a method a
   mixin brought, a name with no version there) */
static const LrDef *lr_alias_origin(Compiler *c, int cls, const LrDef *v) {
  const char *nm = v->target;
  LoadPoint p = elab_point_of(c, v->node);
  for (;;) {
    const LrDef *d = NULL;
    if (!nm || elab_method_at(c, cls, nm, 0, p, &d) != ELAB_YES || !d) return NULL;
    if (d->kind == LR_DEF || d->kind == LR_DEFINE_METHOD) return d;
    if (d->kind != LR_ALIAS) return NULL;
    nm = d->target;
    p = elab_point_of(c, d->node);
  }
}

/* The references recorded before the header that makes their class
   (LR_LATER), as the walk leaves them: the class, or not known */
static void lr_later_settle(Compiler *c) {
  LoadRecord *r = c->lrec;
  for (int i = 0; i < r->ncls; i++) {
    LrClass *k = &r->cls[i];
    for (int j = 0; j < k->nmix; j++)
      if (lr_later(c, &k->mix[j].mod, k->mix[j].ref) == LR_LATER) k->mix[j].mod = LR_UNKNOWN_CLASS;
    if (k->has_sup && lr_later(c, &k->sup, k->sup_ref) == LR_LATER) k->sup = LR_UNKNOWN_CLASS;
  }
}

static void lr_mixin_dups_settle(Compiler *c);

static void lr_autoload_settle(Compiler *c);

/* The scope walk of each file's top level, in the order the load phase
   runs them (elab_points_walk), which records what each statement defines
   once the walk has passed it, in that order. Besides the record, a
   statement's record reads what the program names before the walk (the
   method names, the builtins it reopens) and the classes registration has
   made so far; a reference to a builtin before the header that makes its
   class waits for it (lr_later). Check mode makes the record again after
   the walk and reports where the two differ. A form the walk runs splices
   through host h (elab_walk_host), which lowers each splice at once: the
   walk reaches its statements next. */
void elab_program(Compiler *c, struct HostStep *h) {
  LoadRecord *r = lr_get(c);
  int nroots = nt_nroots(c->nt);
  ElabRec x = { c, r, NULL, NULL, NULL, sp_xmalloc((size_t)nroots), 0 };
  if (!x.vmain) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  lr_hist_heads(r, LR_BUCKETS, 0);   /* (empty: the histories are made from here) */
  /* each file's top level starts private: its methods are Object's private ones */
  for (int f = 0; f < nroots; f++) x.vmain[f] = BVIS_PRIVATE;
  lr_names_take(c);
  int nautoloads = c->nautoloads;
  /* Until the receiver chains are known, a candidate registration must
     not supply a constant or make its file reachable during the walk. */
  if (nautoloads && (r->auto_forms || r->names_any)) {
    r->nauto_owner = c->nt->count;
    r->auto_owner = sp_xcalloc((size_t)r->nauto_owner, sizeof *r->auto_owner);
    r->auto_pending = 1;
    c->nautoloads = 0;
  }
  lr_reopens_take(c);
  lr_refl_take(c);
  r->rec = &x;
  r->host = h;
  h->now = 1;
  elab_points_walk(c, 1);
  h->now = 0;
  r->host = NULL;
  double t0 = sp_timing_now();   /* the record's own cost after the walk (the map's is an_elab_points) */
  lr_record_upto(r, r->nst);
  lr_settle_regions(c);
  lr_later_settle(c);
  lr_record_unplaced(c);
  r->recorded = 1;
  lr_early_settle(c);
  lr_words_refine(c);
  while (lr_nested_hold(c)) lr_record_again(&x);   /* (without the bodies in a value it must keep unplaced) */
  if (r->auto_pending) {
    c->nautoloads = nautoloads;
    lr_autoload_settle(c);
    r->unseen = 0;
    if (c->nautoloads) {
      r->runs_of = -1;   /* the retained files can now be entered by autoload */
      lr_record_again(&x);
    }
  }
  if (r->check) {   /* the same record made after the walk, as a check */
    lr_check_held(c);
    char *walked = lr_dump_text(c);
    lr_record_again(&x);
    lr_check_walked(c, walked);
    free(walked);
  }
  lr_autoload_filter(c);
  r->rec = NULL;
  free(x.fc); free(x.fs); free(x.vs); free(x.vmain);
  lr_mixin_dups_settle(c);
  lr_copy_scopes(c);
  lr_def_owners(c, r->check ? LR_OWNERS_WALK | LR_OWNERS_HELD : 0);
  elab_mark_versions(c);
  lr_block_cond_dms(c);
  sp_timing_end(t0, "an_elab_record", "");
}

static int lr_applied(Compiler *c, const LrDef *v);

/* A define_method in a builder's block (`S = Struct.new(:a) do ... end`)
   that the load phase does not apply whenever the block runs
   (elab_def_applied: under a run-time condition, in a loop, a case, a
   rescue) defines its method only when that code runs. Its open history's
   entry answers a call (ver_named_one); it is marked cond_lone, so that a
   question about the method by name is refused (ver_refl_named). One left
   without a class is refused, as a def there is. The block is the body of
   the class the write made, whose nodes the walk gave that class
   (node_cbody). */
static void lr_block_cond_dms(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  unsigned char *blk = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int ci = 0; ci < c->nclasses; ci++) {
    int nb = 0;
    const LrOpen *o = elab_class_bodies(c, ci, &nb);
    for (int i = 0; i < nb && !blk[ci]; i++)
      blk[ci] = nt_kind(nt, o[i].node) == NK_ConstantWriteNode || nt_kind(nt, o[i].node) == NK_LocalVariableWriteNode;
  }
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    int dn = sc->def_node, ci = dn >= 0 && dn < c->node_cap ? c->node_cbody[dn] : -1;
    if (sc->is_cmethod || ci < 0 || ci >= c->nclasses || !blk[ci]) continue;
    if (nt_kind(nt, dn) != NK_CallNode || !is_define_method_name(nt_str(nt, dn, "name"))) continue;
    if ((sc->class_id >= 0 && elab_def_applied(c, dn)) || elab_body_def(c, dn) >= 0) continue;   /* (in a method's body: its version) */
    if (sc->class_id >= 0) { nt_node_set_int(nt, dn, "cond_lone", 1); continue; }
    nt_node_set_int(nt, dn, "struct_cond_dm", 1);
    nt_node_set_str(nt, dn, "name", "raise");
    nt_node_set_ref(nt, dn, "receiver", -1);
    nt_node_set_ref(nt, dn, "block", -1);
    nt_node_set_ref(nt, dn, "arguments", -1);
  }
  free(blk);
}

/* A def's or define_method's owner, the class side it defines on, is a
   fact of the frame it is written in: each method scope the scope walk made
   of one the record holds takes its history's, whether or not a load point
   applies it (a def under a condition or in an iterator's block, one in a
   body the walk does not place), and a define_method unrolled over computed
   names, which no history holds, takes the class of the record's body it
   runs in (lr_unrolled_owners). The walk's own class stays for what the
   record holds no entry of: a def in a method body it does not version,
   in a lambda or a block kept to run later, on an object, or in a frame
   whose class the record does not know (a class_eval on a value). check, under SPINEL_ELAB_CHECK:
   LR_OWNERS_WALK, where the walk's class differs (as the walk leaves the
   scopes); LR_OWNERS_HELD, each def or define_method the walk made a scope
   of that the record has no owner for, and why. */
static int lr_def_on_object(const NodeTable *nt, int def);
static void lr_unrolled_owners(Compiler *c);
/* Is method body `body` (LrDef.body) a def of a `class << x` body? */
static int lr_body_in_sclass(Compiler *c, int body) {
  int np = 0;
  const int *par = elab_node_parents(c, &np);
  int up = body > 0 && body < np && nt_kind(c->nt, body) == NK_DefNode ? par[body] : -1;
  if (up >= 0 && up < np && nt_kind(c->nt, up) == NK_StatementsNode) up = par[up];
  return up >= 0 && nt_kind(c->nt, up) == NK_SingletonClassNode;
}
static void lr_def_owners(Compiler *c, int check) {
  LoadRecord *r = c->lrec;
  unsigned char *held = check & LR_OWNERS_HELD ? sp_xcalloc((size_t)c->nscopes + 1, 1) : NULL;
  if ((check & LR_OWNERS_HELD) && !held) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    int cls = h->a == LR_MAIN ? -1 : h->a;
    for (int j = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      if ((v->kind != LR_DEF && v->kind != LR_DEFINE_METHOD) || !v->scope || v->scope >= c->nscopes) continue;
      if (held) held[v->scope] = h->a < LR_MAIN ? 2 : 1;
      if (h->a < LR_MAIN) continue;
      Scope *sc = &c->scopes[v->scope];
      /* (a def in a method of a `class << self` body, LrDef.body, takes
         the singleton the record resolves for that frame, which the walk
         does not read: no difference to report) */
      if ((check & LR_OWNERS_WALK) && !lr_body_in_sclass(c, v->body)) {
        LrCheck *f = lr_family(r, "the record's def owners");
        f->asked++;
        if ((sc->class_id != cls || sc->is_cmethod != h->b) && f->differ++ < LR_CHECK_SHOW)
          fprintf(stderr, "spinel-elab-check: owner %s walk=%d/%d record=%d/%d\n", sc->name, sc->class_id, sc->is_cmethod, cls, h->b);
      }
      if (sc->class_id != cls || sc->is_cmethod != h->b) { sc->class_id = cls; sc->is_cmethod = h->b; comp_touch_scope_shape(c, sc->idx); c->lrec->hgen++; }
    }
  }
  lr_unrolled_owners(c);
  for (int n = 0; held && n < r->ndscope; n++) {
    int s = r->dscope[n];
    /* (a class ivar's accessor is the compiler's: no history, by design) */
    if (!s || s >= c->nscopes || held[s] == 1 || is_class_ivar_accessor_name(c->scopes[s].name)) continue;
    LrCheck *f = lr_family(r, "the record's def owners: a def left to the walk's class");
    f->asked++;
    if (f->differ++ < LR_CHECK_SHOW) {
      char d[96];
      lr_node_desc(c, n, d, sizeof d);
      const char *why = held[s] ? "in a frame of no known class" : lr_def_on_object(c->nt, n) ? "on an object"
                        : elab_body_def(c, n) >= 0 ? "in a method body" : "with no entry in the record";
      fprintf(stderr, "spinel-elab-check: owner %s left to the walk (%s), %s, walk=%d/%d\n", c->scopes[s].name, d, why,
              c->scopes[s].class_id, c->scopes[s].is_cmethod);
    }
  }
  free(held);
}

/* A define_method statement that unrolls, `[lits].each { |v|
   define_method("m_#{v}") { } }`, one method scope per element on the
   inner call (collect_dm_each_unroll): its names are computed, so no
   history holds it, but it defines on the class of the body it is a
   statement of, as the record has its statements: in a placed body, a
   record statement whose frame is the body's (a class's LrOpen) that the
   load phase applies (lr_stmt_applied): in the arm a constant condition
   takes, which the record folds, but not under a run-time condition, which
   only the run time decides, nor in an iterator's block, where the walk's
   class stays (lr_block_cond_dms refuses one in a class builder's block);
   in a body the walk does not place, one of its own statements, as
   lr_body_defs has them. */
static void lr_unrolled_owner(Compiler *c, int call, int ci) {
  int dn = nt_kind(c->nt, call) == NK_CallNode ? dm_each_inner(c->nt, call) : -1;
  for (int k = 0; dn >= 0 && k < c->nscopes; k++)
    if (c->scopes[k].def_node == dn && c->scopes[k].class_id != ci) { c->scopes[k].class_id = ci; comp_touch_scope_shape(c, c->scopes[k].idx); c->lrec->hgen++; }
}
static void lr_unrolled_owners(Compiler *c) {
  LoadRecord *r = elab_fresh(c);
  int *fc = sp_xmalloc(sizeof(int) * (size_t)(r->nst + 1));
  for (int e = 0; e < r->nst; e++) fc[e] = -1;
  for (int ci = 0; ci < c->nclasses; ci++) {
    int nb = 0;
    const LrOpen *o = elab_class_bodies(c, ci, &nb);
    for (int i = 0; i < nb; i++) {
      const LrStmt *f = lr_stmt_of(r, o[i].node);
      int n = 0;
      const int *st = !f && o[i].body >= 0 && nt_kind(c->nt, o[i].body) == NK_StatementsNode ? nt_arr(c->nt, o[i].body, "body", &n) : NULL;
      if (f) fc[f - r->st] = ci;
      for (int k = 0; k < n; k++) lr_unrolled_owner(c, st[k], ci);
    }
  }
  for (int e = 0; e < r->nst; e++) {
    const LrStmt *s = &r->st[e];
    if (s->frame >= 0 && fc[s->frame] >= 0 && lr_stmt_applied(s, 0, s->may) == 1) lr_unrolled_owner(c, s->node, fc[s->frame]);
  }
  free(fc);
}

/* See analyze.h */
int elab_body_self_object(Compiler *c, int node) {
  LoadRecord *r = c->lrec && c->lrec->walk ? c->lrec : elab_fresh(c);
  int rec = r->recorded && !r->walk;   /* (the registration's walk: the tree's parents) */
  const int *par = rec ? lr_par(c, 0) : comp_parent_map(c);
  int n = rec ? r->n : c->nt->count, fs = LR_FS_NONE;
  if (!par || node < 0 || node >= n) return -1;
  int at;
  lr_body_frame(c, par, n, node, -1, 1, &fs, &at);
  /* (the frame it stopped at is a define_method's block, or else a method's body or an instance_eval's block) */
  return fs == LR_FS_OBJECT && at >= 0 && nt_kind(c->nt, at) == NK_BlockNode && par[at] >= 0 && nt_ref(c->nt, par[at], "block") == at &&
         is_define_method_name(nt_str(c->nt, par[at], "name")) ? par[at] : -1;
}
/* See analyze.h */
int elab_body_call_owner(Compiler *c, int call) {
  LoadRecord *r = elab_fresh(c);
  const int *par = r->recorded && call >= 0 && call < r->n && lr_body_call(c, call) >= 0 ? lr_par(c, 0) : NULL;
  if (!par) return 0;
  lr_body_forms(c, par, r->n);
  return call < r->nbown && r->bown[call];
}
/* See analyze.h */
int elab_body_call_version(Compiler *c, int call, int *cls, int *sg) {
  LoadRecord *r = elab_fresh(c);
  const int *par = r->recorded && call >= 0 && call < r->n && lr_body_call(c, call) >= 0 ? lr_par(c, 0) : NULL;
  char b[ELAB_FORM_NAME_CAP];
  const char *nm = par ? elab_call_form_name(c->nt, call, 0, b, sizeof b, NULL) : NULL;
  const LrHist *h = nm && lr_body_target(c, par, r->n, call, 0, cls, sg) ? lr_hist(r, *cls, *sg, nm, 0) : NULL;
  for (int j = 0; h && j < h->n; j++) if (h->v[j].node == call && h->v[j].body) return h->v[j].body;
  return -1;
}

static int lr_refl_has(char *const *l, int n, const char *name);
/* See analyze.h */
int elab_method_captured(Compiler *c, const char *name) {
  const LoadRecord *r = c->lrec;
  return r && r->recorded && name && lr_refl_has(r->refl_maker, r->nrefl_maker, name);
}

/* See analyze.h */
int elab_definer_hook_live(Compiler *c, int cls, int sg, const char *form) {
  const char *hook[2];
  ElabVersion hv[1];
  int nh = cls >= 0 && c->lrec && c->lrec->recorded ? definition_form_hooks(form, sg, hook) : 0;
  for (int i = 0; i < nh; i++)
    if (lr_named(c, hook[i]) && lr_chain_versions(c, cls, 1, hook[i], hv, 1) != 0) return 1;
  return 0;
}

/* See analyze.h */
int elab_def_applied(Compiler *c, int def) {
  LoadRecord *r = elab_fresh(c);
  const LrStmt *s = lr_stmt_of(r, def);
  if (!s || s->region < 0) return 1;
  if (s->fpartial && s->rep >= 0 && dm_each_inner(c->nt, r->st[s->rep].node) == def) s = &r->st[s->rep];
  return lr_def_applied(c, def, s, 0, s->may) == 1;
}

/* Is def node `def` on an object: on a receiver neither self nor a
   constant (`def obj.m`), which value flow homes (register_singleton_defs)? */
static int lr_def_on_object(const NodeTable *nt, int def) {
  int recv = nt_kind(nt, def) == NK_DefNode && nt_ref(nt, def, "receiver") >= 0 ? nt_def_receiver(nt, nt_ref(nt, def, "receiver")) : -1;
  NodeKind k = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  return k != NK_SelfNode && k != NK_ConstantReadNode && k != NK_ConstantPathNode;
}

static void lr_settle_add(LoadRecord *r, int fam, int node, int cls, int sg, int may, int vis0, const char *name) {
  r->set = lr_grow(r->set, &r->cset, r->nset, sizeof *r->set);
  r->set[r->nset++] = (LrSettle){ fam, node, cls, sg, may, vis0, name };
}

/* The answers stored as the record was made (LrSettle), made again once all
   of it is. They were asked of the histories as the walk had made them, and
   a file in a region after region 0 is walked after everything the entry
   does, so they are blind to it: a method it defines would have changed a
   "runs no program code", a module it defines a mixin's, a method it makes
   private an alias's visibility. Asked again of the whole histories the
   same questions answer UNKNOWN across regions, and are the same where no
   other region matters. In the order the answers depend on one another:
   the classes a mixin and a superclass name, then the forms, the calls and
   the aliases. An answer that can only be taken back by a later region is
   all that changes: a mixin whose module the record no longer knows makes
   its call opaque, as an unknown module does at the time. */
static void lr_settle_regions(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (r->nregion < 2) return;
  for (int i = 0; i < r->ncls; i++) {
    LrClass *k = &r->cls[i];
    for (int j = 0; j < k->nmix; j++) {
      /* (`extend self` names the module whose body it is in, which the walk
         took and no later region changes; the lookup has no class for self) */
      if (nt_kind(c->nt, k->mix[j].ref) == NK_SelfNode) continue;
      int mod = lr_class_ref_at(c, k->mix[j].ref, NULL), was = k->mix[j].mod;
      k->mix[j].mod = mod;
      if (mod < 0 && mod != LR_LATER && !(was < 0 && was != LR_LATER) && i >= 1)
        lr_version(r, LR_KEY_OPAQUE, lr_const_owner(i - 1), "", (LrDef){ k->mix[j].node, LR_OPAQUE, LR_OPAQUE_DEFINES, (unsigned char)elab_mixin_may(c, &k->mix[j]), 0, NULL });
    }
    if (k->has_sup) k->sup = lr_class_ref_at(c, k->sup_ref, NULL);
  }
  for (int i = 0; i < r->nset; i++) {
    const LrSettle *t = &r->set[i];
    LrHist *h;
    if (t->fam == SET_RUNS) {
      h = lr_hist(r, LR_KEY_RUNS, t->node, "", 0);
      if (h && h->n) h->v[h->n - 1].vis = (unsigned char)lr_form_answer(c, t->node, t->cls, t->sg);
    }
    else if (t->fam == SET_OPAQUE) {
      h = lr_hist(r, LR_KEY_OPAQUE, lr_const_owner(t->cls), "", 0);
      int seen = 0;
      for (int j = 0; h && j < h->n; j++) seen |= h->v[j].node == t->node;
      int o = !seen && t->cls >= 0 ? lr_opaque_call(c, t->node, t->cls, t->sg) : 0;
      if (o) lr_version(r, LR_KEY_OPAQUE, lr_const_owner(t->cls), "", (LrDef){ t->node, LR_OPAQUE, (unsigned char)o, (unsigned char)t->may, 0, NULL });
    }
    else {
      h = lr_hist(r, t->cls, t->sg, t->name, 0);
      const char *tg = NULL;
      for (int j = 0; h && j < h->n; j++)
        if (h->v[j].node == t->node && (h->v[j].kind == LR_ALIAS || h->v[j].kind == LR_DEF) && h->v[j].target) {
          tg = h->v[j].target;
          int ov = tg && !t->sg ? lr_original_vis(c, t->cls, tg, t->node) : -1;   /* as lr_method asks it: a builtin's visibility is no history */
          if (ov < 0 && tg) ov = lr_vis_at(c, t->cls, tg, t->sg, elab_point_of(c, t->node));
          h->v[j].vis = (unsigned char)(ov >= 0 ? ov : t->vis0);
        }
    }
  }
}

/* ---- by name ----
   The method histories of one name across the classes, chained through
   LrHist.nlink from the name's entry; nver counts the versions they hold.
   A version is an entry that gives or takes the method (a def, a
   define_method, an attr, an alias, a module_function copy, an undef or
   remove), not a visibility change. lr_vers_index indexes the histories as
   they stand, again once more entries have been recorded. */
typedef struct LrVers { const char *name; int first, nver, next, pend, alias; unsigned char captured, replaced, late, visvar, supply, vgate; } LrVers;   /* vgate: elab_method_vis_gated's, 1 no, 2 yes; captured: elab_version_captured's memo, 1 no, 2 yes; visvar: elab_method_vis_varies's, the same; supply: lr_vers_unordered's, the same; replaced: one history holds two versions, or an alias; late: lr_late_make's, 1 no history late, 2 one is, 3 none asked; pend: the histories asked that are not late yet; alias: the first alias of the name, in LoadRecord.valias, -1 for none */

static int lr_is_version(const LrDef *v) { return v->kind <= LR_REMOVE && !v->unplaced && !v->absent; }

static void lr_vers_index(LoadRecord *r) {
  if (r->vers_head && r->indexed == r->nentries) return;
  if (!r->vers_head) r->vers_head = sp_xmalloc(sizeof(int) * LR_BUCKETS);
  for (int b = 0; b < LR_BUCKETS; b++) r->vers_head[b] = -1;
  r->nvers = 0;
  for (int i = 0; i < r->nhist; i++) {
    LrHist *h = &r->hist[i];
    h->nlink = -1;
    if (h->a < LR_MAIN) continue;
    unsigned b = lr_hash(0, 0, h->name);
    int k = r->vers_head[b];
    while (k >= 0 && !sp_streq(r->vers[k].name, h->name)) k = r->vers[k].next;
    if (k < 0) {
      r->vers = lr_grow(r->vers, &r->cvers, r->nvers, sizeof *r->vers);
      k = r->nvers++;
      r->vers[k] = (LrVers){ h->name, -1, 0, r->vers_head[b], 0, -1 };
      r->vers_head[b] = k;
    }
    h->nlink = r->vers[k].first;
    r->vers[k].first = i;
    int nh = 0;
    for (int j = 0; j < h->n; j++) {
      nh += lr_is_version(&h->v[j]);
      if (h->v[j].kind == LR_ALIAS && !h->v[j].unplaced) r->vers[k].replaced = 1;
    }
    r->vers[k].nver += nh;
    if (nh > 1) r->vers[k].replaced = 1;
  }
  /* each alias on its target's entry, where the target has a history */
  r->nvalias = 0;
  for (int i = 0; i < r->nhist; i++)
    for (int j = 0; r->hist[i].a >= LR_MAIN && j < r->hist[i].n; j++) {
      const LrDef *v = &r->hist[i].v[j];
      if (v->kind != LR_ALIAS || !v->target || v->unplaced || v->absent) continue;
      int k = r->vers_head[lr_hash(0, 0, v->target)];
      while (k >= 0 && !sp_streq(r->vers[k].name, v->target)) k = r->vers[k].next;
      if (k < 0) continue;
      r->valias = lr_grow(r->valias, &r->cvalias, r->nvalias, sizeof *r->valias);
      r->valias[r->nvalias] = (struct LrValias){ i, j, r->vers[k].alias };
      r->vers[k].alias = r->nvalias++;
    }
  r->indexed = r->nentries;
}

static LrVers *lr_vers(LoadRecord *r, const char *name) {
  if (!name) return NULL;
  lr_vers_index(r);
  for (int k = r->vers_head[lr_hash(0, 0, name)]; k >= 0; k = r->vers[k].next)
    if (sp_streq(r->vers[k].name, name)) return &r->vers[k];
  return NULL;
}

/* May class or module k be on cls's chain (its singleton's when sg) at p: main, a class the record does not name, or
   lr_in_ancestry's answer? lr_unordered_supply's "on", asked of the classes that hold an unplaced def */
static int lr_in_ancestry(Compiler *c, int cls, int sg, int k, LoadPoint p);
static int lr_chain_may_hold(Compiler *c, int cls, int sg, int k, LoadPoint p) {
  return k <= LR_MAIN || lr_in_ancestry(c, cls, sg, k, p);
}
/* ...either way and at no point: may a call on class a meet what class b defines, or the other way round (a body's
   class against the class of an unplaced def; a mixin may put a module on any chain: no point decides it) */
static int lr_chains_may_meet(Compiler *c, int a, int b, int sg) {
  LoadPoint none = { -1, -1, -1 };
  return lr_chain_may_hold(c, a, sg, b, none) || lr_chain_may_hold(c, b, sg, a, none);
}
/* Is a version of `name` a body in a value placed on class cls's side sg one it must hold: a kin of initialize, or a
   name the record holds an unplaced def of on its side in a class that may share cls's chain? */
static int lr_unplaced_def(const LrDef *v);
static int lr_vers_unordered(Compiler *c, LrVers *x);
static int lr_name_held(Compiler *c, int cls, int sg, const char *name) {
  LoadRecord *r = c->lrec;
  if (!name) return 0;
  if (lr_kin_name(name, sg)) return 1;
  LrVers *x = lr_vers(r, name);
  for (int i = x && lr_vers_unordered(c, x) ? x->first : -1; i >= 0; i = r->hist[i].nlink) {   /* (no history of the name holds one: one test per name, not a walk of its histories) */
    const LrHist *h = &r->hist[i];
    if (h->b != sg || !lr_chains_may_meet(c, cls, h->a, sg)) continue;
    for (int j = 0; j < h->n; j++) if (lr_unplaced_def(&h->v[j])) return 1;
  }
  return 0;
}
/* The bodies in a value the record placed (lr_nested_body) that it must keep unplaced, as it records every other body
   it does not place (lr_body_defs): a body that recorded a version of `initialize` or a kin of it, which the plan
   answers no body's version of, or of a name that has an unplaced def on its side in a class that may share the
   version's class's chain. The versions are the body's own entries in the record (LrNbody.h: every form that makes a
   method, a def, an alias, an attr, a definer call or a copy, with each name it defines), not a list of forms. An
   unplaced def (the `initialize` or private def a lambda makes) may have run before the call, and the supply rule
   (lr_unordered_supply) lets it show only where no placed def of the name is on the chain, which this body's would
   now be. A body held makes unplaced defs of its own, its versions', so the holds close over them here
   (lr_nested_hold_close) rather than one record made again per body a hold reaches. Marks each such body
   (LrNbody.held) and says whether one is new: the record is made again without them (elab_program) and asked again,
   for the facts of a chain may change with the bodies held. Each round only adds holds, so it ends. */
static void lr_nested_hold_close(Compiler *c, int *wl, int nwl);
static int lr_nested_hold(Compiler *c) {
  LoadRecord *r = c->lrec;
  int nwl = 0;
  int *wl = sp_xmalloc(sizeof(int) * (size_t)(r->nnb + 1));
  for (int b = 0; b < r->nnb; b++) {
    if (r->nb[b].placed <= 0 || r->nb[b].held) continue;
    for (int i = r->nb[b].h; i >= 0 && !r->nb[b].held; i = r->nbh[i].next) {
      const LrHist *h = &r->hist[r->nbh[i].hist];
      if (lr_name_held(c, h->a, h->b, h->name)) { r->nb[b].held = 1; wl[nwl++] = b; }
    }
  }
  if (nwl) lr_nested_hold_close(c, wl, nwl);
  free(wl);
  return nwl > 0;
}
/* ...the bodies held wl[0..nwl) (room for every body) and those their versions reach: a placed body with a version of
   one of their names on the same side, in a class that may share the chain of the held version's class, which the
   held body's def, unplaced once the record is made again, would reach as lr_name_held does. A worklist over the
   held versions' histories, each taken once: one walk of the histories of its name, not a record per body reached */
static void lr_nested_hold_close(Compiler *c, int *wl, int nwl) {
  LoadRecord *r = c->lrec;
  int *by = sp_xmalloc(sizeof(int) * (size_t)(r->nhist + 1)), *bnext = sp_xmalloc(sizeof(int) * (size_t)(r->nnbh + 1));
  unsigned char *done = sp_xcalloc((size_t)r->nhist + 1, 1);
  for (int i = 0; i < r->nhist; i++) by[i] = -1;
  for (int i = 0; i < r->nnbh; i++) { bnext[i] = by[r->nbh[i].hist]; by[r->nbh[i].hist] = i; }   /* (the bodies' versions by history) */
  while (nwl) {
    int b = wl[--nwl];
    for (int i = r->nb[b].h; i >= 0; i = r->nbh[i].next) {
      int hs = r->nbh[i].hist;
      if (done[hs]) continue;
      done[hs] = 1;
      const LrHist *h = &r->hist[hs];
      const LrVers *x = lr_vers(r, h->name);
      for (int k = x ? x->first : -1; k >= 0; k = r->hist[k].nlink) {
        if (r->hist[k].b != h->b) continue;
        int meet = -1;
        for (int j = by[k]; j >= 0; j = bnext[j]) {
          int b2 = r->nbh[j].body;
          if (r->nb[b2].held || r->nb[b2].placed <= 0) continue;
          if (meet < 0) meet = lr_chains_may_meet(c, r->hist[k].a, h->a, h->b);
          if (!meet) break;
          r->nb[b2].held = 1;
          wl[nwl++] = b2;
        }
      }
    }
  }
  free(by); free(bnext); free(done);
}

int elab_method_versions(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded ? lr_vers(r, name) : NULL;
  return x ? x->nver : 0;
}

static int lr_refl_has(char *const *l, int n, const char *name) {
  return n && bsearch(&name, l, (size_t)n, sizeof *l, lr_name_cmp);
}
/* Does a reader name a name the record cannot read (refl_any), or list a chain's methods (refl_cell_list's bit 4)?
   A placed def's calls are the table's either way: such a reader answers a def by its table, whichever name it
   lists. A body's version it reads by the cells (cplan_list_cells), so no reader asks the body's late bit. */
static int lr_refl_wide(const LoadRecord *r) {
  return r->refl_any || (r->refl_cell_list & 4);
}
/* Does a respond_to? the cells may answer (refl_cell) answer `name` from
   the table after all: where the side is not a class's own class side
   (cside 0), in a program that defines respond_to_missing?
   (respond_to_missing_defined), or where one of the name's versions
   removes it (cplan_cmethod_presence declines a remove; an undef's cell
   says the method is gone while it is live)? */
static int lr_refl_cell_table(Compiler *c, const char *name, int cside) {
  LoadRecord *r = c->lrec;
  if (!lr_refl_has(r->refl_cell, r->nrefl_cell, name) && !(cside && (r->refl_cell_list & 1))) return 0;
  if (!cside || respond_to_missing_defined(c)) return 1;
  const LrVers *x = lr_vers(r, name);
  for (int h = x ? x->first : -1; h >= 0; h = r->hist[h].nlink)
    for (int j = 0; j < r->hist[h].n; j++)
      if (r->hist[h].v[j].kind == LR_REMOVE) return 1;
  return 0;
}
/* the first version of history h, NULL for none */
static const LrDef *lr_first_version(const LrHist *h) {
  for (int j = 0; j < h->n; j++) if (lr_is_version(&h->v[j])) return &h->v[j];
  return NULL;
}
/* Is version v of name, on the instance side unless cside, recorded under a
   condition, of a name a Kernel row answers (respond_to_missing?)? A call may
   meet it unmade at any count: the name's entry has the row for its else arm,
   or NoMethodError in a class without Kernel (ver_named_kind), and takes the
   version by its cell at each count the calls pass (ver_named_add) */
int elab_version_held_row(const LrDef *v, const char *name, int cside) {
  return !cside && v->may && bop_kernel_answers(name, -1, 0);
}
static int lr_body_word_of(const LrHist *h);
static int lr_version_extent(Compiler *c, const LrHist *h, const LrDef *v);
static void lr_open_make(Compiler *c);
/* Is h a history of defs alone (one or more: a class's def and its
   reopenings') on a chain that holds another history of the name the load
   phase leaves open (elab_history_open)? Its late bit is asked of a name
   of several histories all the same: the open history's entry reaches h's
   defs past its own versions (its else arm's super, a layer entry,
   pos_entry), which takes them by h's cells where a call may meet them
   unmade, and the chain's entry, whose else arm a call that may meet no
   version of either history takes (ct_version_at) */
static int lr_late_defs_beside_open(Compiler *c, const LrVers *x, const LrHist *h) {
  LoadRecord *r = c->lrec;
  int n = 0, open = 0;
  for (int j = 0; j < h->n; j++) {
    if (!lr_is_version(&h->v[j])) continue;
    if (h->v[j].kind != LR_DEF) return 0;
    n++;
  }
  if (!n) return 0;
  lr_open_make(c);
  for (int g = x->first; g >= 0 && !h->open; g = r->hist[g].nlink) open |= &r->hist[g] != h && r->hist[g].open;
  ElabVersion vs[16];
  for (int k = LR_MAIN; open && k + 1 < r->ncls; k++) {
    int nv = lr_chain_versions(c, k, 0, x->name, vs, 16), mine = 0, other = 0;
    for (int i = 0; i < nv; i++) {
      mine |= &r->hist[vs[i].hist] == h;
      other |= &r->hist[vs[i].hist] != h && r->hist[vs[i].hist].open;
    }
    if (mine && other) return 1;
  }
  return 0;
}
/* Is the late bit asked of history h of x's name, one of nh histories
   that hold a version (lr_late_make)? */
static int lr_late_asked(Compiler *c, const LrVers *x, const LrHist *h, int nh) {
  const LoadRecord *r = c->lrec;
  int cside = h->a >= 0 && h->b;
  int str_reader = !cside && h->a >= 0 && h->a == comp_core_class(c, CORE_STRING) && is_string_boxed_reader(x->name);
  const LrDef *fv = lr_first_version(h);
  if (!fv) return 0;
  /* (a class side's body word: a reader of the name reads its cells or bars the word, lr_cside_unfollowed, so a
     call takes the face entry, ct_face_for, whichever readers answer from the table) */
  if (cside && lr_body_word_of(h)) return 1;
  int extent = lr_version_extent(c, h, fv) || lr_body_word_of(h);
  /* (a program that defines respond_to_missing? answers its presence readers, and on the class side its lists too,
     from the tables, which no cell tells: a body's version a reader there names is not late, so the guard and the
     call it guards answer alike; a reader of the cells there, with respond_to_missing? as its else, makes this go) */
  if (extent && respond_to_missing_defined(c) &&
      (r->refl_any || lr_refl_has(r->refl, r->nrefl, x->name) || lr_refl_has(r->refl_cell, r->nrefl_cell, x->name) ||
       lr_refl_has(r->refl_capt, r->nrefl_capt, x->name) ||
       (cside && (lr_refl_cell_table(c, x->name, 1) || lr_refl_has(r->refl_fixed[1], r->nrefl_fixed[1], x->name))))) return 0;
  /* (defs beside an open history: their calls take the open history's entry, whose super reaches the layer over
     the defs' cells, or the chain's, and a reader of the name reads those entries' cells, presence_cells, or takes
     their arms, cplan_method_arms, as the call does: no reader exempts them) */
  int beside = !extent && nh > 1 && !cside && !str_reader && lr_late_defs_beside_open(c, x, h);
  /* (on the instance side, a presence reader of the name, a respond_to?, defined? or method_defined? the plan's
     presence answers (cplan_presence), reads the cells as the call does: only the readers that answer from the table
     (refl_fixed) or make a Method keep it off) */
  int table_read = cside ? lr_refl_has(r->refl, r->nrefl, x->name)
                         : lr_refl_has(r->refl_fixed[0], r->nrefl_fixed[0], x->name) || lr_refl_has(r->refl_maker, r->nrefl_maker, x->name);
  if (!extent && !beside &&
      (lr_refl_wide(r) || (!cside && r->refl_cell_list) || table_read || lr_refl_cell_table(c, x->name, cside) ||
       (!cside && lr_refl_has(r->refl_capt, r->nrefl_capt, x->name)) || (nh > 1 && !cside && !str_reader))) return 0;
  /* (whatever a builtin's method of the name: the else arm's kind asks the
     chain's own, ver_named_kind) */
  if (str_reader || beside || lr_body_word_of(h)) return 1;
  if (cside)
    return bop_class_answers(x->name, 0, 0) || elab_record_cmethod(c, h->a, x->name) || is_definition_hook_name(x->name) ||
           !(builtin_object_method_known(x->name) || core_class_value_answers("Module#", x->name) ||
             (!comp_class_is_module(c, &c->classes[h->a]) &&
              (core_class_value_answers("Class#", x->name) || builtin_class_id_answers(class_builtin_parent(c, h->a), x->name, 1))));
  return !(builtin_object_method_known(x->name) || builtin_instance_name_known(x->name));
}
/* May class-side list call id list the class methods of class a: is a on the chain of the class the list names,
   or a module, whose methods an extend brings in (or a class the list names the record cannot place)? */
static int lr_list_may_list(Compiler *c, int id, int a) {
  int core, k = lr_class_ref_at(c, nt_ref(c->nt, id, "receiver"), &core);
  if (k < LR_MAIN || comp_class_is_module(c, &c->classes[a])) return 1;
  for (int d = 0; k >= LR_MAIN && d <= lr_chain_bound(c); d++, k = lr_super(c, k))
    if (k == a) return 1;
  return 0;
}
/* The late bit of every method history (LrHist.late), once for all of
   them, as of the entries recorded: a call of the name may run before the
   history's first version is made, its statement, or the window of the
   bodies around it (elab_call_window), opening ahead of that version's
   point in its region; any call, where a method body makes that version
   (LrDef.body). The first version opens the method; before it the name
   is absent on that class and side. Whether a call meets that is the
   typed receiver's fact (ct_version_at), asked of the histories on its
   chain (elab_versions_late). Not asked of a history of a name a
   builtin's method answers where the call may reach it, which no entry
   calls: on the instance side Object's or any builtin class's; on a
   class's (or module's) own class side Object's, Module's, and a class's
   Class's or its builtin superclass's class method (core_class_value_answers,
   builtin_class_id_answers), so a name only instances answer (`size`,
   `first`) is asked there. A class-side
   history is asked all the same of a name the class answers on
   itself as a reader, with no argument or block (bop_class_answers), or
   of a record class's own builtin (elab_record_cmethod), whose entry's
   else arm calls that builtin (VK_BUILTIN), or of a definition hook
   (singleton_method_added is Object's too), whose else arm is the core's
   no-op (VK_NOOP). The ask is of
   the name's shape, not one call's; each entry asks again at its own
   arity and keeps the table's answer where the builtin does not take it.
   Of a name of two or more histories, only the class-side ones are
   asked, and one of defs beside an open one (lr_late_defs_beside_open): an
   instance's chain keeps the table's. Nor, but for those defs',
   whose calls' entries every reader of the name reads the cells or takes
   the arms of (presence_cells, cplan_method_arms), one a reflection
   reader names (lr_refl_take): a call it guards would take the entry
   where the reader answers the method is there, and raise where the
   table's answer runs the def. A class's own class-side history is
   asked all the same where the reader is a respond_to? the cells answer
   (refl_cell), or a class-side list on a constant (refl_cell_list, of every
   history its class may list: lr_list_may_list), which read them as the call does
   (cplan_cmethod_presence), unless the table answers it after all
   (lr_refl_cell_table), or a Method's maker that takes the entry
   (refl_capt), which binds as the call does. One the record cannot read
   (refl_any) stops every name, and a list the cells answer
   (refl_cell_list) every placed history on the instance side. A history
   holding a visibility word a method body runs (lr_body_word_of) is asked
   whatever builtin answers the name elsewhere: its calls on the history's
   own chain read the word's visibility. LrVers.late is 2 where some
   history of the name is late. */
/* Does history h hold a visibility word a method body runs (lr_body_word)?
   Whether a call meets it is known only as the body's extent is: the
   history's calls take its entries, whose faces read the visibility cell
   the word writes (lr_version_vis), as a body's version's calls do */
static int lr_body_word_of(const LrHist *h) {
  for (int j = 0; j < h->n; j++) if (h->v[j].kind == LR_VIS && h->v[j].body) return 1;
  return 0;
}
static void lr_late_make(Compiler *c) {
  LoadRecord *r = c->lrec;
  lr_vers_index(r);
  if (r->lated == r->nentries) return;
  r->lated = r->nentries;
  for (int k = 0; k < r->nvers; k++) {
    LrVers *x = &r->vers[k];
    int nh = 0;
    for (int h = x->first; h >= 0; h = r->hist[h].nlink) nh += lr_first_version(&r->hist[h]) != NULL;
    x->pend = 0;
    x->late = 3;
    for (int h = x->first; h >= 0; h = r->hist[h].nlink) {
      LrHist *y = &r->hist[h];
      y->late = lr_late_asked(c, x, y, nh) ? 1 : 3;
      /* (a held Kernel-row name's: its condition may not have run, and its entry's else arm is the row, whichever builtin answers the name) */
      if (lr_first_version(y) && elab_version_held_row(lr_first_version(y), x->name, y->b)) { y->late = x->late = 2; continue; }
      if (y->late == 3) continue;
      if (lr_version_extent(c, y, lr_first_version(y)) || lr_body_word_of(y)) y->late = x->late = 2;   /* (a method body's, or a region's: before its extent opens, lr_version_order; a body's word: lr_body_word_of) */
      else { x->pend++; if (x->late == 3) x->late = 1; }
    }
  }
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    const char *nm[3];
    int nn = call_node_names(c, id, nm);
    /* (a presence reader of a literal name, which the plan's presence answers by the cells as a call of the name
       does, meets the history where it runs as such a call would: lr_late_asked) */
    int pa = 0, pac = 0;
    const char *pq = call_sent_name(c->nt, id, &pa);
    const int *pav = call_args(c->nt, id, &pac);
    if (pq && is_method_presence_query(pq) == 1 && !is_method_object_maker(pq) && pa < pac) {
      const char *qn = vis_arg_name(c->nt, pav[pa]);
      if (qn) nm[nn++] = qn;
    }
    ElabWindow w;
    int win = -1;   /* the node's window: not opened yet, none, or open */
    int all = (r->refl_cell_list & 1) && list_cells_shape(c->nt, id) == 1;   /* (a class-side list asks every name it may list) */
    for (int k = 0; k < (all ? r->nvers : nn); k++) {
      LrVers *x = all ? &r->vers[k] : lr_vers(r, nm[k]);
      for (int h = x ? x->first : -1; h >= 0 && x->pend; h = r->hist[h].nlink) {
        LrHist *y = &r->hist[h];
        if (y->late != 1 || (all && !(y->a >= 0 && y->b && lr_list_may_list(c, id, y->a)))) continue;
        LoadPoint q = elab_point_of(c, lr_first_version(y)->node);
        if (q.region < 0) continue;
        if (win < 0) win = elab_call_window(c, id, &w) == ELAB_YES;
        if (!win) break;
        if (w.from.region == q.region && w.from.seq < q.seq) { y->late = x->late = 2; x->pend--; }
      }
    }
  }
}
int elab_method_late(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded ? lr_vers(r, name) : NULL;
  if (!x || !x->nver) return 0;
  lr_late_make(c);
  return x->late == 2;
}
int elab_versions_late(Compiler *c, const char *name, const ElabVersion *vs, int n) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded ? lr_vers(r, name) : NULL;
  int late = 1;
  if (!x || !x->nver) return 1;
  lr_late_make(c);
  if (n < 0) return x->late == 2 ? 2 : 3;
  for (int i = 0; i < n && late != 2; i++)
    if (r->hist[vs[i].hist].late != 1) late = r->hist[vs[i].hist].late;
  return late;
}

/* Does the record hold an extend, or a singleton class's include or
   prepend: a module's instance methods become an object's own, a class's
   class methods among them? */
static int lr_singleton_mixed(const LoadRecord *r) {
  for (int k = 0; k < r->ncls; k++)
    for (int j = 0; j < r->cls[k].nmix; j++)
      if (elab_mix_on_singleton(r->cls[k].mix[j].kind)) return 1;
  return 0;
}
int elab_method_reflected(Compiler *c, const char *name, int sg) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded || !name) return 0;
  sg = sg != 0;
  return lr_refl_wide(r) || (!sg && r->refl_cell_list) || lr_refl_has(r->refl_table[sg], r->nrefl_table[sg], name) ||
         (sg && lr_refl_has(r->refl_fixed[0], r->nrefl_fixed[0], name) && lr_singleton_mixed(r)) ||
         lr_refl_cell_table(c, name, sg);
}

/* Does a reader name `name`: a Method's maker, a respond_to? the cells answer, any other reader by it; or one name
   any, or a method list the cells answer (refl_cell_list: a class-side list, bit 1, a class's own instance-method
   list, bit 2, a chain's, bit 4), which may name any method of its side */
int elab_method_asked(Compiler *c, const char *name) {
  const LoadRecord *r = c->lrec;
  if (!r || !r->recorded || !name) return 0;
  return r->refl_any || r->refl_cell_list || lr_refl_has(r->refl, r->nrefl, name) || lr_refl_has(r->refl_cell, r->nrefl_cell, name) ||
         lr_refl_has(r->refl_capt, r->nrefl_capt, name);
}

int elab_method_replaced(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded ? lr_vers(r, name) : NULL;
  return x && x->replaced;
}

/* See analyze.h. */
int elab_method_body_word(Compiler *c, const char *name, int sg) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded && name ? lr_vers(r, name) : NULL;
  for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink)
    if ((sg || !r->hist[i].b) && lr_body_word_of(&r->hist[i])) return 1;
  return 0;
}
/* (a visibility word's name, or a send's that may be one: vis_word_call) */
static int lr_vis_word_call_name(const char *n) { return visibility_of_name(n) || class_method_vis_of_name(n) || is_send_family(n); }
/* ...may visibility word id change `name`: it names it (`private def name` too), or takes no name (a section) or
   one only the run knows? */
static int lr_word_may_name(const NodeTable *nt, int id, const char *name) {
  int an = nt_ref(nt, id, "arguments"), ac = 0, skip = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  (void)vis_word_call(nt, id, &skip);
  if (ac <= skip) return 1;
  for (int i = skip; i < ac; i++) {
    int en = 1;
    const int *ev = nt_kind(nt, av[i]) == NK_ArrayNode ? nt_arr(nt, av[i], "elements", &en) : &av[i];
    for (int j = 0; j < en; j++) {
      const char *nm = nt_kind(nt, ev[j]) == NK_DefNode ? nt_str(nt, ev[j], "name") : vis_arg_name(nt, ev[j]);
      if (!nm || sp_streq(nm, name)) return 1;
    }
  }
  return 0;
}
/* See analyze.h. */
int elab_method_vis_unplaced(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded && name ? lr_vers(r, name) : NULL;
  if (!r || !r->recorded || !name) return 1;
  for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink)
    for (int j = 0; j < r->hist[i].n; j++)
      if (r->hist[i].v[j].kind == LR_VIS && r->hist[i].v[j].unplaced) return 1;
  /* (or one the record holds no entry of: a word in a method body or a block it does not place that is no version,
     `class << self; public :m; end` in a body, a section there) */
  int *ids = NULL, n = an_calls_named_if(c, lr_vis_word_call_name, c->nt->count, &ids), seen = 0;
  for (int k = 0; k < n && !seen; k++) {
    int id = ids[k], held = 0;
    if (!vis_word_call(c->nt, id, NULL) || (elab_point_of(c, id).region >= 0 && !elab_in_method_body(c, id) && !elab_in_unplaced_block(c, id)) ||
        !lr_word_may_name(c->nt, id, name))
      continue;
    for (int i = x ? x->first : -1; i >= 0 && !held; i = r->hist[i].nlink)
      for (int j = 0; j < r->hist[i].n && !held; j++) held = r->hist[i].v[j].node == id;
    seen = !held;
  }
  free(ids);
  return seen;
}
/* See analyze.h. */
int elab_method_vis_varies(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  LrVers *x = r && r->recorded ? lr_vers(r, name) : NULL;
  if (!x) return 0;
  if (!x->visvar) {
    int vary = 0, vis = -1;
    for (int i = x->first; i >= 0 && !vary; i = r->hist[i].nlink)
      for (int j = 0; j < r->hist[i].n && !vary; j++) {
        const LrDef *v = &r->hist[i].v[j];
        /* (an undef or remove gives no method to have one) */
        if (v->kind == LR_UNDEF || v->kind == LR_REMOVE) continue;
        if (v->kind == LR_VIS || (vis >= 0 && v->vis != vis)) vary = 1;
        vis = v->vis;
      }
    x->visvar = vary ? 2 : 1;
  }
  return x->visvar == 2;
}

/* See analyze.h. */
int elab_method_may_be_protected(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return 1;
  const LrVers *x = name ? lr_vers(r, name) : NULL;
  for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink)
    for (int j = 0; j < r->hist[i].n; j++) {
      const LrDef *v = &r->hist[i].v[j];
      if (v->kind != LR_UNDEF && v->kind != LR_REMOVE && v->vis == SP_VIS_PROTECTED) return 1;
    }
  return 0;
}

/* See analyze.h. */
int elab_method_may_be_hidden(Compiler *c, const char *name, int on_self) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return 1;
  const LrVers *x = name ? lr_vers(r, name) : NULL;
  for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink)
    for (int j = 0; j < r->hist[i].n; j++) {
      const LrDef *v = &r->hist[i].v[j];
      if (v->kind == LR_UNDEF || v->kind == LR_REMOVE ? 1 : !on_self && v->vis != SP_VIS_PUBLIC) return 1;
    }
  return 0;
}

/* See analyze.h. */
int elab_hidden_may_not_run(Compiler *c, int cls) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return 0;
  for (int i = 0; i < r->nhist; i++) {
    int a = r->hist[i].a;
    if (r->hist[i].b || a < 0 || a >= c->nclasses || (a != cls && !is_descendant(c, a, cls) && !is_descendant(c, cls, a))) continue;
    for (int j = 0; j < r->hist[i].n; j++) {
      const LrDef *v = &r->hist[i].v[j];
      if (v->kind != LR_UNDEF && v->kind != LR_REMOVE && v->vis != SP_VIS_PUBLIC && v->may) return 1;
    }
  }
  return 0;
}

const char *elab_version_name(Compiler *c, int i) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return NULL;
  lr_vers_index(r);
  return i >= 0 && i < r->nvers ? r->vers[i].name : NULL;
}

int elab_method_holder(Compiler *c, const char *name, int i, int *cls, int *sg) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return -1;
  if (i < 0) {
    const LrVers *x = lr_vers(r, name);
    i = x ? x->first : -1;
  }
  else i = r->hist[i].nlink;
  if (i >= 0) { *cls = r->hist[i].a; *sg = r->hist[i].b; }
  return i;
}

/* Each method scope's version facts (analyze.h):
   Scope.versioned when the record holds more than one version of its name
   (a mixin's hidden copy's: the program's name of it), or one that a call
   may run before (elab_method_late), or one a visibility word changes only where the run decides (elab_method_vis_gated);
   Scope.replaced when it is a def's scope that a later scope of the same
   class, side and name takes the method table's place of (a top-level
   method: a later def's), so that the tables answer the later one. */
typedef struct { const char *name; int cls, cm, s; } LrScopeKey;   /* s: -1 - s for a scope no def made */
static int lr_scope_key_cmp(const void *a, const void *b) {
  const LrScopeKey *x = a, *y = b;
  int d = strcmp(x->name, y->name);
  if (d) return d;
  if (x->cls != y->cls) return x->cls < y->cls ? -1 : 1;
  if (x->cm != y->cm) return x->cm - y->cm;
  int xs = x->s < 0 ? -1 - x->s : x->s, ys = y->s < 0 ? -1 - y->s : y->s;
  return xs - ys;
}
void elab_mark_versions(Compiler *c) {
  LoadRecord *r = c->lrec;
  LrScopeKey *keys = NULL;
  int nk = 0;
  if (!r || !r->recorded) return;
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->versioned || sc->replaced) { sc->versioned = sc->replaced = 0; comp_touch_scope(sc->idx); }
    /* (a mixin's hidden copy, a layer below a later one, by the program's
       name: its versions are the module's, told apart under its own) */
    const char *name = sc->mixin_guarded ? comp_scope_user_name(sc) : sc->name;
    const char *vname = (sc->is_include_copy || sc->is_extend_copy) && sc->shadow ? comp_scope_user_name(sc) : name;
    const LrVers *x = vname && sc->def_node >= 0 ? lr_vers(r, vname) : NULL;
    if (!x || (x->nver < 2 && !elab_method_late(c, vname) && (sc->is_cmethod || !elab_method_vis_gated(c, vname)))) continue;
    { sc->versioned = 1; comp_touch_scope(sc->idx); }
    /* an accessor's version (elab_attr_scope) is one the def that ends its
       history replaces; its scope, made after that def's, takes no key */
    if (sc->attr_version) { sc->replaced = 1; continue; }
    const char *dn = nt_kind(c->nt, sc->def_node) == NK_CallNode ? nt_str(c->nt, sc->def_node, "name") : NULL;
    int def = nt_kind(c->nt, sc->def_node) == NK_DefNode || is_define_method_name(dn) || is_define_singleton_method_name(dn);
    if (!x->replaced || (sc->class_id < 0 && !def)) continue;
    if (!(nk & (nk - 1))) keys = sp_xrealloc(keys, sizeof *keys * (size_t)(nk ? 2 * nk : 1));
    keys[nk++] = (LrScopeKey){ name, sc->class_id < 0 ? -1 : sc->class_id, sc->class_id < 0 ? 0 : sc->is_cmethod, def ? s : -1 - s };
  }
  if (nk > 1) qsort(keys, (size_t)nk, sizeof *keys, lr_scope_key_cmp);
  for (int i = 0; i + 1 < nk; i++)
    if (keys[i].s >= 0 && keys[i].cls == keys[i + 1].cls && keys[i].cm == keys[i + 1].cm && sp_streq(keys[i].name, keys[i + 1].name)) {
      Scope *sc = &c->scopes[keys[i].s];
      sc->replaced = 1;
      comp_touch_scope(sc->idx);
    }
  free(keys);
}

/* The parents elab_body_def and elab_runs_with climb: those the map
   placed each node through, the frame's inside it (elab_plan_enter). The
   parent map can answer a node a desugaring left hung nowhere, which still
   holds a child it shares with the node that replaced it. */
const int *elab_node_parents(Compiler *c, int *n) {
  LoadRecord *r = elab_fresh(c);
  /* (while the registration's walk makes the map, which no build has made
     yet, the tree's parents: elab_body_self_object) */
  if (r->walk && !r->up) { *n = c->nt->count; return comp_parent_map(c); }
  *n = r->n;
  return lr_par(c, 0);
}

/* The def node whose body holds node, with no class body or other def
   between; -1 for none. A node of a copy no file's root reaches (a method
   body a pass cloned) is in the body of the node it copies, as the frame
   places it (lr_plan_place) and lr_rta keys it, along a chain of up to 64
   copies. */
static int lr_body_def(const NodeTable *nt, const int *par, int n, int node) {
  for (int depth = 0; node >= 0 && node < n && depth < 64; depth++) {
    int a = node;
    for (int p = par[a]; p >= 0 && p < n; a = p, p = par[p]) {
      NodeKind k = nt_kind(nt, p);
      if (k == NK_DefNode) return p;
      if (nt_is_module_body_kind(k)) return -1;
    }
    int o = par[a] < 0 ? nt_clone_source(nt, a) : -1;
    node = o < a ? o : -1;
  }
  return -1;
}
int elab_body_def(Compiler *c, int node) {
  int n;
  const int *par = elab_node_parents(c, &n);
  return lr_body_def(c->nt, par, n, node);
}

/* Does node run whenever the body of def node `def` runs: is it in that
   body with no lambda, nested def or block kept to run later between? */
int elab_runs_with(Compiler *c, int node, int def) {
  int n;
  const int *par = elab_node_parents(c, &n);
  for (int p = node >= 0 && node < n ? par[node] : -1; p >= 0 && p < n; p = par[p]) {
    if (p == def) return 1;
    if (lr_defers(c, par, p)) return 0;
  }
  return 0;
}

/* The extent entry of body node `node` of the map as it is (the frame's inside
   elab_plan_enter), made at the first ask; NULL for a node that is no body: a
   def, a lambda, an END, a block. The table is of the map's build, and its
   entries are made by ask: lr_extents (lr_run_points) fills the rest. */
static LrExt *lr_ext_make(Compiler *c, int node, int body) {
  LoadRecord *r = c->lrec;
  if (node >= r->cextix) {
    int cap = r->cextix ? r->cextix : 256;
    while (cap <= node) cap *= 2;
    r->extix = sp_xrealloc(r->extix, sizeof(int) * (size_t)cap);
    memset(r->extix + r->cextix, 0, sizeof(int) * (size_t)(cap - r->cextix));
    r->cextix = cap;
  }
  LrExt fresh = { .node = node, .sure = LR_NEVER, .hist = -1, .bind = -1, .count = LR_CNT_MANY, .body = (unsigned char)body,
                  .kept = body == LR_B_LAMBDA || body == LR_B_END };
  if (r->extix[node]) {
    LrExt *e = &r->ext[r->extix[node] - 1];
    if (e->body != body) *e = fresh;   /* (a node that was another kind of body when the entry was made) */
    return e;
  }
  if (r->next == r->cext) {
    r->cext = r->cext ? r->cext * 2 : 64;
    r->ext = sp_xrealloc(r->ext, sizeof *r->ext * (size_t)r->cext);
  }
  r->ext[r->next] = fresh;
  r->extix[node] = ++r->next;
  return &r->ext[r->next - 1];
}
static LrExt *lr_ext_of(Compiler *c, const int *par, int n, int node) {
  NodeKind k = node >= 0 && node < n ? nt_kind(c->nt, node) : NK_NilNode;
  int body = k == NK_DefNode ? LR_B_DEF : k == NK_LambdaNode ? LR_B_LAMBDA : k == NK_PostExecutionNode ? LR_B_END : k == NK_BlockNode ? LR_B_BLOCK : -1;
  if (body < 0) return NULL;
  LrExt *e = lr_ext_make(c, node, body);
  if (body == LR_B_BLOCK) {
    int call = par[node];
    int cb = call >= 0 && call < n && nt_ref(c->nt, call, "block") == node;
    const char *nm = cb ? lr_block_call_name(c->nt, call) : NULL;
    int w = cb ? elab_block_runs(c, call) : ELAB_BLK_UNKNOWN;
    e = lr_ext_make(c, node, body);   /* (the reading may have made entries: the table moved) */
    e->cb = (unsigned char)cb;
    e->runs = (signed char)w;
    e->inplace = nm && (w == ELAB_BLK_NOW || (w == ELAB_BLK_ASSUMED && !is_lazy_chain_name(nm) && !elab_program_may_take(c, nm)));
    e->kept = w == ELAB_BLK_LATER || w == ELAB_BLK_UNKNOWN || (w == ELAB_BLK_ASSUMED && !e->inplace);   /* (a call a method of the program's may take over, a lazy chain's: it may keep the block) */
  }
  return e;
}

/* The first statement def node d's body may run on (LrExt.from): 0 for a def
   the record has no extent of, which opens anywhere */
static int lr_def_from(const LoadRecord *r, int d) {
  return d >= 0 && d < r->cextix && r->extix[d] ? r->ext[r->extix[d] - 1].from : 0;
}

/* Does id run in a body of the kind `which` asks about, climbing the bodies
   around it up to the first def or lambda (a body of its own: its window is the
   def's): an END body, or a block whose call keeps it (LRW_LATER: the record
   answers ELAB_BLK_LATER for), does not run now (LRW_UNPLACED: any answer but
   ELAB_BLK_NOW), or is taken to run at once (LRW_ASSUMED: ELAB_BLK_ASSUMED; with
   kept, only where its typed call target keeps it, blk_kept, which also counts
   a call the record does not know; an END is not one of these), or is kept by
   the record to run at a time the syntax does not tell (LRW_KEPT: LrExt.kept) */
enum { LRW_LATER, LRW_UNPLACED, LRW_ASSUMED, LRW_KEPT };
static int lr_in_body(Compiler *c, const int *par, int n, int id, int which, int kept) {
  for (int a = id; a >= 0 && a < n && par[a] >= 0; a = par[a]) {
    const LrExt *e = lr_ext_of(c, par, n, a);
    if (!e) continue;
    if (e->body == LR_B_DEF || e->body == LR_B_LAMBDA) return 0;
    if (e->body == LR_B_END) {
      if (which != LRW_ASSUMED) return 1;
      continue;
    }
    if (!e->cb) continue;
    if (which == LRW_KEPT) {   /* (an assumed block runs at once by its call's name, or by a lazy chain's; one given to a method of the program's may yield at once as well as keep it: neither is known later) */
      const char *cn = e->cb ? lr_block_call_name(c->nt, par[a]) : NULL;
      if (e->kept && e->runs != ELAB_BLK_ASSUMED && cn && !lr_named(c, cn)) return 1;
      continue;
    }
    if (which == LRW_LATER) { if (e->runs == ELAB_BLK_LATER) return 1; continue; }
    if (which == LRW_UNPLACED) { if (e->runs != ELAB_BLK_NOW) return 1; continue; }
    int marked = (int)nt_int(c->nt, par[a], "blk_kept", 0);
    if (kept && !marked) continue;
    if (e->runs == ELAB_BLK_ASSUMED || (marked && e->runs == ELAB_BLK_UNKNOWN)) return 1;
  }
  return 0;
}

/* Does node run when its statement does, for certain: is every body between it
   and the one it runs in (a def's, or a file's root) a block that runs at once
   where its call runs (LrExt.inplace), with no lambda or END body between? The
   record proves a block runs so (elab_block_runs: ELAB_BLK_NOW, a builtin
   iterator's on a literal of a builtin class no reopening answers the name on,
   or a method of the program's whose body runs it before it answers), or takes
   it to by its call's name (ELAB_BLK_ASSUMED: an iterator, tap, then,
   class_eval and kin, a class builder); such a block counts where no method of
   the program's can take the call over (elab_program_may_take) and no lazy
   enumerator keeps it (a name of is_lazy_chain_name: `l.map { }` on a Lazy held
   in a variable runs when the chain is forced). Any other block may run later,
   and a node whose climb reaches no root is not known. In the call plan's frame,
   whose parents stay as they are, the answer is kept per node (r->once) as of the
   histories it was read through (hgen). */
int elab_blocks_run_at_once(Compiler *c, int node) {
  int n;
  const int *par = elab_node_parents(c, &n);
  LoadRecord *r = c->lrec;
  if (node < 0 || node >= n) return 0;
  if (r->plan_depth && (r->once_of != r->hgen || r->nonce < n)) {
    signed char *m = sp_xrealloc(r->once, (size_t)n);
    int from = r->once_of != r->hgen ? 0 : r->nonce;
    memset(m + from, 0, (size_t)(n - from));
    r->once = m; r->nonce = n; r->once_of = r->hgen;
  }
  if (r->plan_depth && r->once[node]) return r->once[node] - 1;
  int v = node, at = -1;
  for (int p; at < 0 && (p = par[v]) >= 0 && p < n; v = p) {
    const LrExt *e = lr_ext_of(c, par, n, p);
    if (!e) continue;
    if (e->body == LR_B_DEF) at = 1;
    else if (e->body == LR_B_LAMBDA || e->body == LR_B_END || !e->inplace) at = 0;
  }
  if (at < 0) at = par[v] < 0 && nt_kind(c->nt, v) == NK_ProgramNode;
  if (r->plan_depth) r->once[node] = (signed char)(at + 1);
  return at;
}

/* See analyze.h. */
int elab_program_may_take(Compiler *c, const char *nm) {
  return !nm || elab_names_method(c, nm) || elab_names_method(c, METHOD_MISSING_NAME);
}
/* See analyze.h. */
int elab_ie_runs_block_now(Compiler *c, const char *nm) {
  return nm && is_instance_eval_family(nm) && !elab_program_may_take(c, nm);
}

/* The record's readings of a method body's block (lr_def_block): kept for
   later, for certain (a store, a closure that escapes, a hand-on to a call
   that keeps it); not proven; not kept, the block dropped or tested; run
   before the body answers. Combined over a body's uses by lr_def_block;
   one use's reading is the lowest of its parts'. */
enum { LRB_KEEPS = -1, LRB_UNSURE = 0, LRB_NOW = 1, LRB_RUNS = 2 };
static int lr_def_block(Compiler *c, int def);
static int lr_block_value(Compiler *c, int x, int def, const char **names, int *nn);

/* When call q, in the body of def node `def`, runs the block the body
   was given, which q gets as its block's code (a yield or a read of the
   parameter in it) or handed on (`&b`, `&`, `...`, a super's): LRB_KEEPS
   for a call that runs it later than it answers (is_deferred_block_call,
   a lazy chain) or a method of the program's whose body keeps it; LRB_RUNS
   for a builtin iterator on a literal, a method of the program's that does
   not keep it, and a super that reaches Object's builtin of an iterator's
   name that runs it at once (object_iter_runs_now); else LRB_UNSURE. A
   receiverless callee is main's method only where no builtin class
   answers the name (the body runs on a literal, whose class would answer
   first), and is read only when the program defines it once: the body is
   read for every call that reaches it, not as of one. */
static int lr_hand_on(Compiler *c, int q, int def) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, q);
  if (nt_is_super_kind(k))
    return object_iter_runs_now(nt_str(nt, def, "name")) ? LRB_RUNS : LRB_UNSURE;
  if (k != NK_CallNode) return LRB_UNSURE;
  int w = elab_block_when(c, q, 1);
  if (w == ELAB_BLK_LATER) return LRB_KEEPS;
  int t = lr_target_runs_block(c, q);
  if (t) return t > 0 ? LRB_RUNS : LRB_KEEPS;
  const char *nm = nt_str(nt, q, "name");
  int rv = nt_ref(nt, q, "receiver");
  if ((rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && nm && lr_defines(c->lrec, nm)) {
    ElabVersion v[2];
    if (builtin_instance_name_known(nm) || elab_history_versions(c, LR_MAIN, 0, nm, v, 2) != 1 ||
        v[0].v->kind != LR_DEF) return LRB_UNSURE;
    return lr_def_block(c, v[0].v->node);
  }
  return w == ELAB_BLK_NOW ? LRB_RUNS : LRB_UNSURE;
}

/* Does call q make a Proc of its block (`proc { }`, `lambda { }`,
   `Proc.new { }`), whose value then decides when the block runs? */
static int lr_proc_made(Compiler *c, int q) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_kind(nt, q) == NK_CallNode ? nt_str(nt, q, "name") : NULL;
  int rv = nm ? nt_ref(nt, q, "receiver") : -1;
  if (!nm) return 0;
  if (rv < 0) return is_proc_constructor(nm);
  return nt_kind(nt, rv) == NK_ConstantReadNode && is_proc_new(nt_str(nt, rv, "name"), nm);
}

/* How node x, in the body of def node `def`, holds the block the body was
   given, through the blocks and closures around it up to the def: a
   closure made there (a lambda, a Proc made of a block) as its value does
   (lr_block_value); a block as its call does (lr_hand_on); a nested def or
   an END keeps it. LRB_RUNS when every one runs it at once. */
static int lr_body_capture(Compiler *c, int x, int def, const char **names, int *nn) {
  int n, res = LRB_RUNS;
  const int *par = elab_node_parents(c, &n);
  for (int p = x >= 0 && x < n ? par[x] : -1; p >= 0 && p < n && p != def; p = par[p]) {
    NodeKind k = nt_kind(c->nt, p);
    int h;
    if (k == NK_DefNode || k == NK_PostExecutionNode) return LRB_KEEPS;
    if (k == NK_LambdaNode) h = lr_block_value(c, p, def, names, nn);
    else if (k != NK_BlockNode) continue;
    else if (par[p] < 0) h = LRB_UNSURE;
    else h = lr_proc_made(c, par[p]) ? lr_block_value(c, par[p], def, names, nn) : lr_hand_on(c, par[p], def);
    if (h == LRB_KEEPS) return h;
    if (h < res) res = h;
  }
  return res;
}

/* How the value of node x (a read of the block parameter, a closure that
   holds it, or a call on either), in the body of def node `def`, holds the
   block, climbed by the value edges (vp_climb): the receiver of call, (),
   [] or yield: run there; of another call: as that call's value
   (`b.to_proc.call`); handed on as `&b`: as the call does (lr_hand_on);
   written whole to a local: that local's reads stand for it too (names,
   *nn); written anywhere else, an element of an Array or Hash literal, an
   argument, a return's value or the body's: kept; a statement whose value
   is dropped, a truth test or a loop body: not kept. Any other place is
   not proven (LRB_UNSURE). */
static int lr_block_value(Compiler *c, int x, int def, const char **names, int *nn) {
  const NodeTable *nt = c->nt;
  int n;
  const int *par = elab_node_parents(c, &n);
  for (;;) {
    VpUp up;
    VpUpKind k = vp_climb(nt, par, x, VPS_ALL, &up);
    if (k == VPU_DROPPED) return LRB_NOW;
    if (k != VPU_ENDED) return LRB_UNSURE;
    int p = up.parent;
    if (vp_up_def(nt, &up) == def) return LRB_KEEPS;   /* the body's value */
    switch (nt_kind(nt, p)) {
      case NK_CallNode:
        if (nt_ref(nt, p, "receiver") != up.node) return LRB_UNSURE;
        if (is_proc_invoke(nt_str(nt, p, "name"))) return LRB_RUNS;
        x = p;
        continue;
      case NK_BlockArgumentNode:
        if (p >= n || par[p] < 0) return LRB_UNSURE;
        /* a Proc made of the block (`proc(&b)`, `Proc.new(&b)`) is a closure
           like a literal block's: its own value decides, as lr_body_capture
           reads it */
        return lr_proc_made(c, par[p]) ? lr_block_value(c, par[p], def, names, nn) : lr_hand_on(c, par[p], def);
      case NK_LocalVariableWriteNode: {
        const char *wn = nt_str(nt, p, "name");
        for (int i = 0; wn && i < *nn; i++) if (sp_streq(names[i], wn)) return LRB_NOW;
        if (!wn || *nn >= 4) return LRB_UNSURE;
        names[(*nn)++] = wn;
        return LRB_NOW;
      }
      case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
      case NK_InstanceVariableOperatorWriteNode: case NK_GlobalVariableWriteNode: case NK_GlobalVariableOrWriteNode:
      case NK_GlobalVariableAndWriteNode: case NK_GlobalVariableOperatorWriteNode: case NK_ClassVariableWriteNode:
      case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode: case NK_ClassVariableOperatorWriteNode:
      case NK_ConstantWriteNode: case NK_ConstantPathWriteNode: case NK_MultiWriteNode:
      case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_AssocNode: case NK_SplatNode:
      case NK_ArgumentsNode: case NK_ReturnNode:
        return LRB_KEEPS;
      case NK_IfNode: case NK_UnlessNode: case NK_WhileNode: case NK_UntilNode: case NK_AndNode: case NK_OrNode:
        return LRB_NOW;   /* (a predicate, a loop body, `&&`'s left operand) */
      default:
        return LRB_UNSURE;
    }
  }
}

/* Is node x in a closure (a lambda, `proc { }`) before any def? Where that
   closure runs is not where x is. */
static int lr_in_closure(Compiler *c, const int *par, int n, int x) {
  for (int p = x >= 0 && x < n ? par[x] : -1; p >= 0 && p < n; p = par[p]) {
    NodeKind k = nt_kind(c->nt, p);
    if (k == NK_DefNode) return 0;
    if (k == NK_LambdaNode || (k == NK_BlockNode && par[p] >= 0 && lr_proc_made(c, par[p]))) return 1;
  }
  return 0;
}
/* The local writes a lazy chain's reading has followed (elab_lazy_runs):
   a chain-on that reaches one again is a cycle (`a = a.map { }` reads its
   own local). The array is storage, not a limit the reading sets: past
   it, the reading answers -1, as past cap. */
typedef struct { int n, w[16]; } LrChainWrites;
/* The call that runs value x as its receiver (is_proc_invoke), into sites:
   1. For elab_closure_runs (every 0), one not itself in a closure; 0 where x
   goes anywhere else. For every call that may run it (every 1, lr_closure_sites),
   one wherever it stands, of a name no method of the program's takes; 0 for a
   value dropped, -1 where x goes anywhere else. -1 past cap. */
static int lr_closure_use(Compiler *c, const int *par, int n, int x, LrChainWrites *seen, int every, int *sites, int cap) {
  VpUp up;
  VpUpKind k = vp_climb(c->nt, par, x, VPS_ALL, &up);
  const char *nm = k == VPU_ENDED && nt_kind(c->nt, up.parent) == NK_CallNode && nt_ref(c->nt, up.parent, "receiver") == up.node ? nt_str(c->nt, up.parent, "name") : NULL;
  (void)seen;
  if (every && k == VPU_DROPPED) return 0;
  if (!nm || !is_proc_invoke(nm) || (every ? lr_named(c, nm) : lr_in_closure(c, par, n, up.parent))) return every ? -1 : 0;
  if (cap < 1) return -1;
  sites[0] = up.parent;
  return 1;
}
/* The calls that run value v (a closure, a lazy chain) as their receiver,
   use answering them for each use of the value (how many sites it adds,
   -1 where it does not know them all, or past cap; every and seen handed
   on): v's own, or, where v is written whole to a local, each read of it in the
   same body (a write that reads it too, `l ||= ...`, does not). How many,
   into sites[0..cap); -1 past cap and where use answers -1. every: -1
   also where a write reads that local, or the write's own value is used
   (`other = (l = v)`, `f(l = v)`), so that the sites are every place v
   runs. */
static int lr_value_runs(Compiler *c, const int *par, int n, int v,
                         int (*use)(Compiler *, const int *, int, int, LrChainWrites *, int, int *, int), int every,
                         LrChainWrites *seen, int *sites, int cap) {
  const NodeTable *nt = c->nt;
  int ns = 0, m;
  VpUp up;
  if (vp_climb(nt, par, v, VPS_ALL, &up) != VPU_ENDED || nt_kind(nt, up.parent) != NK_LocalVariableWriteNode)
    return use(c, par, n, v, seen, every, sites, cap);
  static const NodeKind reads[] = { NK_LocalVariableReadNode, NK_LocalVariableOperatorWriteNode,
                                    NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode };
  VpUp wu;
  VpUpKind wk = every ? vp_climb(nt, par, up.parent, VPS_ALL, &wu) : VPU_DROPPED;
  if (wk != VPU_DROPPED && wk != VPU_ROOT && !(wk == VPU_ENDED && (vp_up_loop(nt, &wu) >= 0 || vp_up_effect_clause(nt, &wu))))
    return -1;
  const char *ln = nt_str(nt, up.parent, "name");
  int body = elab_body_def(c, up.parent);
  for (int j = 0; ln && j < 4; j++)
    NT_FOREACH_KIND(nt, reads[j], x) {
      if (x >= n || !sp_streq(nt_str(nt, x, "name"), ln) || elab_body_def(c, x) != body) continue;
      if (!j) {
        if ((m = use(c, par, n, x, seen, every, sites + ns, cap - ns)) < 0) return -1;
        ns += m;
      }
      else if (every) return -1;
    }
  return ns;
}
int elab_closure_runs(Compiler *c, int id, int *sites, int cap) {
  const NodeTable *nt = c->nt;
  int n, lam = -1;
  const int *par = elab_node_parents(c, &n);
  for (int p = id >= 0 && id < n ? par[id] : -1; p >= 0 && p < n && lam < 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || (k == NK_BlockNode && !(par[p] >= 0 && lr_proc_made(c, par[p])))) return -1;
    if (k == NK_LambdaNode) lam = p;
    else if (k == NK_BlockNode) lam = par[p];
  }
  return lam < 0 ? -1 : lr_value_runs(c, par, n, lam, lr_closure_use, 0, NULL, sites, cap);
}

/* Does call, taking a builtin lazy chain as its receiver, force it and
   answer a value that is not the chain: a forcing name
   (is_lazy_forcing_name; one that forces only given a block, with a
   literal one: `&b` may hand on nil) the program does not define? */
static int lr_lazy_forces(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int b = nt_ref(nt, call, "block"), argc = 0;
  const int *av = call_args(nt, call, &argc);
  int splat = 0;
  for (int i = 0; i < argc; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    if (ak == NK_SplatNode || ak == NK_ForwardingArgumentsNode) splat = 1;
    else if (ak == NK_KeywordHashNode) {
      int ke = 0; const int *kv = nt_arr(nt, av[i], "elements", &ke);
      for (int j = 0; j < ke; j++)
        if (nt_kind(nt, kv[j]) == NK_AssocSplatNode) { splat = 1; break; }
    }
  }
  return is_lazy_forcing_name(nm, b >= 0 && nt_kind(nt, b) == NK_BlockNode, splat ? 0 : argc) &&
         (!c->lrec || !(c->lrec->names_any || c->lrec->nanon || lr_defines(c->lrec, nm)));
}
static int lr_lazy_value_runs(Compiler *c, const int *par, int n, int q, LrChainWrites *seen, int *sites, int cap);
/* The calls that force lazy chain x, a use of it, for lr_lazy_value_runs:
   the call taking it as its receiver where that forces it (lr_lazy_forces),
   or, where that chains it on (lr_lazy_later's reading), the calls that
   force the chain it answers; -1 where x goes anywhere else (a call that
   hands it on as it is, `each` with no block, `itself`, `dup`: one the
   record does not follow) */
static int lr_lazy_use(Compiler *c, const int *par, int n, int x, LrChainWrites *seen, int every, int *sites, int cap) {
  VpUp up;
  (void)every;
  VpUpKind k = vp_climb(c->nt, par, x, VPS_ALL, &up);
  if (k != VPU_ENDED || nt_kind(c->nt, up.parent) != NK_CallNode || nt_ref(c->nt, up.parent, "receiver") != up.node) return -1;
  if (lr_lazy_forces(c, up.parent)) {
    if (cap < 1) return -1;
    sites[0] = up.parent;
    return 1;
  }
  return lr_lazy_chain_call(c->lrec, nt_str(c->nt, up.parent, "name"), NULL) ? lr_lazy_value_runs(c, par, n, up.parent, seen, sites, cap)
                                                                        : -1;
}
/* The calls that force the lazy chain call q answers: past the calls that
   chain it on in its expression, its value's uses (lr_value_runs, every);
   -1 where its value is written to a local a chain-on of the same chain
   was already followed through (seen) */
static int lr_lazy_value_runs(Compiler *c, const int *par, int n, int q, LrChainWrites *seen, int *sites, int cap) {
  const NodeTable *nt = c->nt;
  VpUp up;
  VpUpKind k;
  while ((k = vp_climb(nt, par, q, VPS_ALL, &up)) == VPU_ENDED && nt_kind(nt, up.parent) == NK_CallNode &&
         nt_ref(nt, up.parent, "receiver") == up.node && lr_lazy_chain_call(c->lrec, nt_str(nt, up.parent, "name"), NULL))
    q = up.parent;
  if (k == VPU_ENDED && nt_kind(nt, up.parent) == NK_LocalVariableWriteNode) {
    for (int i = 0; i < seen->n; i++) if (seen->w[i] == up.parent) return -1;
    if (seen->n >= (int)(sizeof seen->w / sizeof seen->w[0])) return -1;
    seen->w[seen->n++] = up.parent;
  }
  return lr_value_runs(c, par, n, q, lr_lazy_use, 1, seen, sites, cap);
}
int elab_lazy_runs(Compiler *c, int id, int *sites, int cap) {
  const NodeTable *nt = c->nt;
  int n, q = -1;
  LrChainWrites seen = { 0 };
  const int *par = elab_node_parents(c, &n);
  for (int p = id >= 0 && id < n ? par[id] : -1; p >= 0 && p < n && q < 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_LambdaNode || k == NK_PostExecutionNode) return -1;
    if (k != NK_BlockNode || par[p] < 0 || nt_ref(nt, par[p], "block") != p) continue;
    int w = elab_block_runs(c, par[p]);
    if (w == ELAB_BLK_LATER && nt_kind(nt, par[p]) == NK_CallNode &&
        (!c->lrec || !(c->lrec->names_any || c->lrec->nanon)) && lr_lazy_later(c, par[p]) > 0) q = par[p];
    else if (w != ELAB_BLK_NOW) return -1;
  }
  return q < 0 ? -1 : lr_lazy_value_runs(c, par, n, q, &seen, sites, cap);
}

int elab_def_keeps_block(Compiler *c, int def) {
  return c->lrec && lr_def_block(c, def) == LRB_KEEPS;
}

/* How the body of def node `def` holds the block it is given (LRB_*), from
   its uses: a yield, a read of the block parameter (or of a local it, or a
   closure holding it, is written to whole: `blk = b`, the &-parameter
   rewrite's `__bpv_b = b`, `l = lambda { yield }`) as a value
   (lr_block_value), a hand-on of the block it does not name (`&`, `...`, a
   super that takes no block of its own), each through the blocks and
   closures around it (lr_body_capture). It keeps the block when some use
   keeps it and none runs it now or is unsure: a body that also runs it now
   (or may) keeps the call's reading by name, which a run now answers
   right. It runs it now when every use does or drops it, at least one
   runs it, and none keeps it or is unsure. A write of the parameter drops
   the block, and a yield under a condition runs now or not at all, as an
   iterator's zero runs. Read through the def's own nodes, once per def
   (bread); a def asked while its own reading is in progress (a recursive
   hand-on) answers LRB_UNSURE. A def read inside such a cycle (two helpers
   that hand on to each other) caches the LRB_UNSURE it got, and a later ask
   for that def alone gets it where a fresh reading might be definite. That
   is safe, for LRB_UNSURE keeps the call's reading by name, and the answer
   is the same on every compile of a program, though it depends on which
   def is asked first. */
static int lr_def_block(Compiler *c, int def) {
  NodeTable *nt = (NodeTable *)c->nt;
  LoadRecord *r = c->lrec;
  if (def < 0 || def >= nt->count || nt_kind(nt, def) != NK_DefNode) return LRB_UNSURE;
  if (def >= r->nbread) {
    signed char *nb = sp_xrealloc(r->bread, (size_t)nt->count);
    memset(nb + r->nbread, 0, (size_t)(nt->count - r->nbread));
    r->bread = nb; r->nbread = nt->count;
  }
  if (r->bread[def]) return r->bread[def] == 1 ? LRB_UNSURE : r->bread[def] - 3;
  r->bread[def] = 1;
  int ps = nt_ref(nt, def, "parameters"), bp = ps >= 0 ? nt_ref(nt, ps, "block") : -1;
  const char *names[4] = { bp >= 0 ? nt_str(nt, bp, "name") : NULL };
  int nn = names[0] ? 1 : 0, nids = 0, keeps = 0, runs = 0, unsure = 0;
  int *ids = nt_subtree_ids(nt, &def, 1, &nids);
  for (int pass = 0, grew = 1; grew && !(keeps && (runs || unsure)); pass++) {
    int before = nn;
    for (int i = 0; i < nids && !(keeps && (runs || unsure)); i++) {
      int x = ids[i], h = LRB_NOW;
      if (elab_body_def(c, x) != def) continue;
      switch (nt_kind(nt, x)) {
        case NK_YieldNode:
          if (pass == 0) h = lr_body_capture(c, x, def, names, &nn);
          break;
        case NK_SuperNode: case NK_ForwardingSuperNode:
          if (pass == 0 && nt_ref(nt, x, "block") < 0) {
            h = lr_body_capture(c, x, def, names, &nn);
            if (h != LRB_KEEPS) { int o = lr_hand_on(c, x, def); h = o < h ? o : h; }
          }
          break;
        case NK_ForwardingArgumentsNode: case NK_BlockArgumentNode: {
          if (pass || (nt_kind(nt, x) == NK_BlockArgumentNode && nt_ref(nt, x, "expression") >= 0)) break;
          int n, q = -1;
          const int *par = elab_node_parents(c, &n);
          for (q = x < n ? par[x] : -1; q >= 0 && q < n && nt_kind(nt, q) == NK_ArgumentsNode; q = par[q]) {}
          h = lr_body_capture(c, x, def, names, &nn);
          if (h != LRB_KEEPS) { int o = q >= 0 ? lr_hand_on(c, q, def) : LRB_UNSURE; h = o < h ? o : h; }
          break;
        }
        case NK_LocalVariableReadNode: {
          const char *vn = nt_str(nt, x, "name");
          int in = -1;
          for (int j = 0; vn && j < nn; j++) if (sp_streq(names[j], vn)) in = j;
          if (in < 0) break;
          h = lr_body_capture(c, x, def, names, &nn);
          if (h != LRB_KEEPS) { int o = lr_block_value(c, x, def, names, &nn); h = o < h ? o : h; }
          break;
        }
        default: break;
      }
      if (h == LRB_KEEPS) keeps = 1;
      else if (h == LRB_UNSURE) unsure = 1;
      else if (h == LRB_RUNS) runs = 1;
    }
    grew = nn > before;
  }
  free(ids);
  int res = keeps ? (runs || unsure ? LRB_UNSURE : LRB_KEEPS) : unsure ? LRB_UNSURE : runs ? LRB_RUNS : LRB_NOW;
  r->bread[def] = (signed char)(res + 3);
  return res;
}

/* The method of the program's that call `call` runs, as the record binds
   it: on a literal of a builtin class no header of the program reopens, a
   name the class does not answer itself reaches Object's, main's methods
   (a public top-level def): the version live at the call (an alias's
   original), whose body the record reads for how it holds the block
   (lr_def_block). 1 when it runs it only before it answers, -1 when it
   keeps it; 0 for none (the builtin's; a private one, which CRuby refuses
   to call there, so the block never runs), and for a body whose reading
   proves neither or a version the record cannot place at the call (a def
   in a loop's block): the call keeps its reading by name. */
static int lr_target_runs_block(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  const char *nm = nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  int rv = nm ? nt_ref(nt, call, "receiver") : -1;
  const char *cls = rv >= 0 ? lr_literal_class(nt_kind(nt, rv)) : NULL;
  if (!r || !cls || !lr_defines(r, nm) || builtin_answers_ahead_of(cls, nm, "Object") || lr_reopen_answers(c, cls, nm)) return 0;
  LoadPoint p = elab_point_of(c, call);
  for (int hop = 0; hop < 8; hop++) {
    const LrDef *d = NULL;
    /* A call in a method body has no place in the load (no region): the
       version live there is the one at the load's end, which the body may
       not see when it runs. Read the callee only when main defines the name
       once and Object has no method of that name of its own, as lr_hand_on
       reads a receiverless callee: where Object answers it, the call
       reaches that until the def, and it runs the block at once. */
    if (p.region < 0) {
      ElabVersion hv[2];
      if (object_instance_method_name(nm) || elab_history_versions(c, LR_MAIN, 0, nm, hv, 2) != 1) return 0;
    }
    if (elab_method_at(c, LR_MAIN, nm, 0, p, &d) != ELAB_YES || !d) return 0;
    int vis = hop ? SP_VIS_PUBLIC : elab_method_vis_at(c, LR_MAIN, nm, 0, p);   /* (the called name's, not an alias's original's) */
    if (vis == SP_VIS_PRIVATE || vis == SP_VIS_PROTECTED) return 0;
    if (d->kind != LR_ALIAS || !d->target) return d->kind == LR_DEF ? lr_def_block(c, d->node) : 0;
    nm = d->target;
    p = elab_point_of(c, d->node);
  }
  return 0;
}

/* ---- the queries ---- */
/* The live version of history h at p (late: as of the load's end; LR_ONCE:
   at p on the first run of the bodies around it, which may run again):
   ELAB_YES, ELAB_NO (none: ask on), LR_STOP (undefined here), ELAB_UNKNOWN. */
enum { LR_STOP = ELAB_STOP, LR_ONCE = 2 };
/* Is p after node's statement in the statement list holding it, or in a
   body nested in a later statement of that list (the same branch has run
   the statement)? Climbs the statements whose bodies hold p's, as deep as
   p is nested. */
static int lr_stmt_dominates(const LoadRecord *r, int node, LoadPoint p) {
  const LrStmt *sv = lr_stmt_of(r, node);
  if (!sv || sv->region < 0 || sv->list < 0 || p.region != sv->region || p.seq < 0 || p.seq >= r->nst) return 0;
  for (int x = p.seq; x >= 0; x = r->st[x].up)
    if (r->st[x].list == sv->list) return x > (int)(sv - r->st);
  return 0;
}
/* ...and has may version v run when p does: its statement has, and v with
   it (no condition inside the statement, LR_MAY_IN)? */
static int lr_may_dominates(const LoadRecord *r, const LrDef *v, LoadPoint p) {
  return v->may != LR_MAY_IN && lr_stmt_dominates(r, v->node, p);
}

/* Does child x of node p run before its child y? Two elements of one
   list run in its order; other children in the walk's (node ids, as
   elab_order orders a statement's nodes), a ref that runs after the
   arrays (elab_ref_last) last. */
static int lr_child_first(const NodeTable *nt, int p, int x, int y) {
  for (int i = 0, na = nt_num_arrs(nt, p); i < na; i++) {
    int m = 0, ix = -1, iy = -1;
    const int *v = nt_arr_at(nt, p, i, &m);
    for (int j = 0; j < m; j++) { if (v[j] == x) ix = j; if (v[j] == y) iy = j; }
    if (ix >= 0 && iy >= 0) return ix < iy;
  }
  int lx = elab_ref_last(nt, p, x), ly = elab_ref_last(nt, p, y);
  return lx != ly ? ly : x < y;
}

/* Does node run whenever the statement it stands in runs: is every edge from
   it up to that statement one that runs its child when it runs itself (an
   assignment's value, a multiple assignment's, a call's argument or receiver,
   parentheses, a statement list's member, an Array's or a Hash's element, key or
   value), but for a block, which its call runs
   when it decides, and the arguments of a `&.` call, which run only on a
   receiver that is not nil? Any other edge (a condition, a branch, a
   short-circuit, defined?, an op-write's value, a begin, a rescue modifier, a
   string's interpolation) is not known to. That the statement itself runs (not under
   a condition, in a block or a rescue) is for the caller to ask: its may,
   partial and kept. */
/* ...climbing from node to top, the statement's node, in the parents par (n nodes) */
static int lr_runs_up_to(const NodeTable *nt, const int *par, int n, int node, int top) {
  for (int v = node; v != top; v = par[v]) {
    if (v < 0 || v >= n || par[v] < 0) return 0;
    int pv = par[v];
    NodeKind k = nt_kind(nt, pv);
    if (k == NK_CallNode && (nt_ref(nt, pv, "block") == v || (nt_safe_nav(nt, pv) && nt_ref(nt, pv, "receiver") != v))) return 0;
    if (k != NK_CallNode && k != NK_ArgumentsNode && k != NK_ParenthesesNode && k != NK_StatementsNode && k != NK_MultiWriteNode &&
        k != NK_LocalVariableWriteNode && k != NK_InstanceVariableWriteNode && k != NK_ConstantWriteNode &&
        k != NK_ArrayNode && k != NK_HashNode && k != NK_KeywordHashNode && k != NK_AssocNode) return 0;
  }
  return 1;
}
static int lr_runs_with_stmt(Compiler *c, int node) {
  int n;
  const int *par = elab_node_parents(c, &n);
  const LrStmt *s = lr_stmt_of(c->lrec, node);
  return s && lr_runs_up_to(c->nt, par, n, node, s->node);
}

/* How node d of n's statement runs against n, as CRuby runs them: a
   call runs after its operands, so d in n's receiver, arguments or block
   argument runs before it, and d in n's block in it, after it; other two
   part at a node, whose children run in their order (lr_child_first). A d
   ahead of n on a path that may not run whenever the node where they part
   does (elab_child's spine: a branch, the right side of `&&` or `||`, a
   block, a lambda or a method body) may not have run. PROG_BEFORE,
   PROG_AFTER, or PROG_UNKNOWN, as during the registration's walk, which
   has no parents yet (lr_run_order_on climbs the parents par, of np
   nodes, given). */
static int lr_run_order_on(Compiler *c, const int *par, int np, int d, int n) {
  const NodeTable *nt = c->nt;
  int may = 0;
  for (int x = d; par && x >= 0 && x < np && par[x] >= 0; x = par[x]) {
    int p = par[x], y = n;
    if (p == n) {
      if (x == nt_ref(nt, n, "block") && nt_kind(nt, x) == NK_BlockNode) return PROG_AFTER;
      return may ? PROG_UNKNOWN : PROG_BEFORE;
    }
    while (y >= 0 && y < np && par[y] != p) y = par[y];
    if (y >= 0 && y < np) return !lr_child_first(nt, p, x, y) ? PROG_AFTER : may ? PROG_UNKNOWN : PROG_BEFORE;
    ElabPos pp = { .e = 0, .kind = EP_SPINE };
    ElabPos q = elab_child(c, p, x, &pp);
    may |= q.may || q.partial || q.defer || q.kept || (q.bits & LR_LATE);
  }
  return PROG_UNKNOWN;
}
static int lr_run_order(Compiler *c, int d, int n) {
  int np = 0;
  const int *par = elab_node_parents(c, &np);
  return lr_run_order_on(c, par, np, d, n);
}

/* The history of h's name that is one entry of Object's method table with
   h: main's top level and the program's reopening of Object define into
   one table (lr_walk_object), so main's history and Object's instance
   history of a name are its one entry, whose versions write one cell
   (ElabVersion.cell). NULL for any other history, and where either holds
   only the defs of a reopened Kernel, which the desugar puts in both
   (desugar_kernel_reopen): those are Kernel's entry, not Object's. */
static int lr_kernel_only(Compiler *c, const LrHist *h) {
  int any = 0;
  for (int j = 0; h && j < h->n; j++)
    if (lr_is_version(&h->v[j]) && !(any = nt_int(c->nt, h->v[j].node, "kernel_def", 0))) return 0;
  return any;
}
static const LrHist *lr_table_twin(Compiler *c, const LrHist *h) {
  LoadRecord *r = c->lrec;
  int o = lr_core(r, CORE_OBJECT);
  const LrHist *t = h && !h->b && o >= 0 && (h->a == LR_MAIN || h->a == o) ? lr_hist(r, h->a == LR_MAIN ? o : LR_MAIN, 0, h->name, 0) : NULL;
  return t && !lr_kernel_only(c, h) && !lr_kernel_only(c, t) ? t : NULL;
}
/* the record's order of entry v's statement, as elab_sort_key's */
static long long lr_entry_key(const LoadRecord *r, const LrDef *v) {
  int e = v->node >= 0 && v->node < r->n ? r->at[v->node] : -1;
  return ((long long)(e >= 0 ? e : INT_MAX) << 32) | (unsigned)v->node;
}
/* The last entry of history h before p (late: of the load phase), with
   those of its twin t (lr_table_twin; NULL: none) in the record's order,
   in *out (when asked): ELAB_YES, ELAB_NO for none, ELAB_UNKNOWN when one in
   another region or one that may not have run comes after the last sure
   one -- at the load phase's end too, as elab_written_before answers.
   A may entry counts as sure at a p its branch has run it for
   (lr_may_dominates). skip_vis passes over the visibility versions of a
   method. A constant history with only uncertain writes supplies a
   candidate in *out. An entry in the statement of p's node, a method
   body's or a block's in it too, runs as lr_run_order orders it against
   that node, under the condition the node runs under; where that order
   is not sure, the statement's answers. */
static int lr_version_order(Compiler *c, const LrHist *h, const LrDef *v, LoadPoint p, int late);
static int lr_last_before(Compiler *c, const LrHist *h, const LrHist *t, LoadPoint p, int late, int skip_vis, const LrDef **out) {
  int unsure = 0;
  LoadRecord *r = c->lrec;
  int take = r->collect && h && h->a == -2 - (int)ELAB_CONST;   /* a constant's writes, for elab_class_candidates */
  int at = !late && p.region >= 0 && p.node >= 0 && p.node < r->n && r->at[p.node] == p.seq;
  for (int i = h ? h->n - 1 : -1, j = t ? t->n - 1 : -1; i >= 0 || j >= 0;) {
    const LrHist *vh = j < 0 || (i >= 0 && lr_entry_key(r, &h->v[i]) > lr_entry_key(r, &t->v[j])) ? h : t;
    const LrDef *v = vh == h ? &h->v[i--] : &t->v[j--];
    if (take && v->unplaced) r->cand_bad = 1;
    if ((skip_vis && v->kind == LR_VIS) || v->unplaced || v->absent) continue;
    int in = at && !v->body && v->node >= 0 && v->node < r->n && r->at[v->node] == p.seq;
    int o = in ? lr_run_order(c, v->node, p.node) : PROG_UNKNOWN;
    if (o == PROG_UNKNOWN) o = lr_version_order(c, vh, v, p, late);
    if (o == PROG_UNKNOWN || (o == PROG_BEFORE && !in && v->may && (late == 1 || !lr_may_dominates(c->lrec, v, p)))) {
      unsure = 1;
      if (out && (h->a == LR_KEY_CONST || h->a == LR_KEY_AUTO) && !*out) *out = v;
      if (take) r->cand = lr_grow(r->cand, &r->ccand, r->ncand, sizeof *r->cand), r->cand[r->ncand++] = v;
      continue;
    }
    if (o != PROG_BEFORE) continue;
    if (out) *out = v;
    if (take) r->cand = lr_grow(r->cand, &r->ccand, r->ncand, sizeof *r->cand), r->cand[r->ncand++] = v;
    return unsure ? ELAB_UNKNOWN : ELAB_YES;
  }
  return unsure ? ELAB_UNKNOWN : ELAB_NO;
}

/* Does a body around point p run again, and hold statement q (any when q is -1): one a loop or an iterator makes
   (LrStmt.rep: a loop's, an iterator's block, a begin body a rescue may retry), or a begin with a rescue clause,
   which `retry` runs over from its start and whose clauses it reaches again? A statement after p in such a body may
   run before p, and the walk has not recorded it yet when it stands at p. */
static int lr_repeat_holds(const LoadRecord *r, const NodeTable *nt, LoadPoint p, int q) {
  for (int e = r->st[p.seq].rep; e >= 0; e = r->st[e].rep)
    if (q < 0 || q <= r->st[e].last) return 1;
  for (int e = r->st[p.seq].up; e >= 0; e = r->st[e].up)
    if (nt_kind(nt, r->st[e].node) == NK_BeginNode && nt_ref(nt, r->st[e].node, "rescue_clause") >= 0 && (q < 0 || q <= r->st[e].last)) return 1;
  return 0;
}
/* Does the statement of point p run again: a loop's, or in a body that does
   (lr_repeat_holds)? */
static int lr_stmt_repeats(const LoadRecord *r, const NodeTable *nt, LoadPoint p) {
  NodeKind k = nt_kind(nt, r->st[p.seq].node);
  return nt_is_while_or_until_kind(k) || lr_repeat_holds(r, nt, p, -1);
}
/* May node's statement, which comes after p, also run before p: is it in
   a body around p that runs again (lr_repeat_holds), or in the body of a
   loop whose condition p is? */
static int lr_runs_again(Compiler *c, int node, LoadPoint p) {
  LoadRecord *r = c->lrec;
  LoadPoint q = elab_point_of(c, node);
  if (p.region < 0 || elab_cmp(p, q) != PROG_BEFORE) return 0;
  NodeKind k = nt_kind(c->nt, r->st[p.seq].node);
  return ((nt_is_while_or_until_kind(k)) && q.seq <= r->st[p.seq].last) || lr_repeat_holds(r, c->nt, p, q.seq);
}
/* ...for an entry of history h (past its visibility versions with
   skip_vis) */
static int lr_hist_runs_again(Compiler *c, const LrHist *h, LoadPoint p, int skip_vis) {
  for (int i = h ? h->n - 1 : -1; i >= 0; i--)
    if (!(skip_vis && h->v[i].kind == LR_VIS) && lr_runs_again(c, h->v[i].node, p)) return 1;
  return 0;
}

/* Does history h hold an entry the version entries do not arm: a
   visibility word (`private :m`), whose change they do not hold yet, or an
   alias that makes no method of the program's (of a builtin's method, or of
   one nothing answers: no version, since the builtin is not one)? The ask of
   which entry is live then stays as it was. A word that runs at a time the
   record does not order (LR_UNPLACED_LATER) is no entry of the load's: the
   arms keep the defs' visibility for it (lr_version_vis). */
static int lr_hist_unarmed(const LrHist *h) {
  for (int i = 0; h && i < h->n; i++)
    if ((h->v[i].kind == LR_VIS && h->v[i].unplaced != LR_UNPLACED_LATER) || h->v[i].absent || (h->v[i].kind == LR_ALIAS && h->v[i].scope <= 0)) return 1;
  return 0;
}

/* ...of a method: an undef stops the search (LR_STOP), a removal passes it
   on; a visibility change (`private :m`) counts only when vis asks for it.
   An entry after p that may run before it on the body's next run leaves
   the answer unknown. */
static int lr_own(Compiler *c, const LrHist *h, const LrHist *t, LoadPoint p, int late, int vis, const LrDef **out) {
  const LrDef *v = NULL;
  int o = lr_last_before(c, h, t, p, late, !vis, &v);
  if (out && v) *out = v;
  if (!late && (lr_hist_runs_again(c, h, p, !vis) || lr_hist_runs_again(c, t, p, !vis))) return ELAB_UNKNOWN;
  return o != ELAB_YES ? o : v->kind == LR_UNDEF ? LR_STOP : v->kind == LR_REMOVE ? ELAB_NO : ELAB_YES;
}
/* The visibility main's alias at p of an original that main's own history
   does not hold takes (lr_method), or -1: main's table is Object's, so the
   original is what Object's lookup finds, Object's entries and then
   Kernel's, a visibility word among them (`class Object; private :hash;
   end`); where it finds none, with no definer the record cannot read (an
   opaque entry) in main's, Object's or Kernel's, a builtin's, whose
   visibility CRuby's table gives (`alias inspect hash` is public) */
static int lr_main_alias_vis(Compiler *c, const char *target, LoadPoint p) {
  int ks[3] = { LR_MAIN, lr_core(c->lrec, CORE_OBJECT), lr_core(c->lrec, CORE_KERNEL) }, late = p.region < 0;
  const LrDef *d = NULL;
  for (int k = 1; k < 3; k++) {
    int o = ks[k] >= 0 ? lr_search(c, ks[k], 0, target, -1, p, late, 1, &d, 0) : ELAB_NO;
    if (o != ELAB_NO) return o == ELAB_YES && d ? d->vis : -1;
  }
  for (int k = 0; k < 3; k++)
    if (ks[k] >= LR_MAIN && lr_last_before(c, lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(ks[k]), "", 0), NULL, p, late, 0, NULL) != ELAB_NO) return -1;
  return lr_search(c, LR_MAIN, 0, target, -1, p, late, 1, &d, 0) == ELAB_NO ? core_vis_of_bit(core_method_vis("Object", target, 1, NULL)) : -1;
}

/* The class searched after cls: its superclass, Object (main's methods and
   constants) for a class with none; none (LR_UNKNOWN_CLASS) for a module
   and for Object itself */
static int lr_super(Compiler *c, int cls) {
  if (cls < 0 || cls >= c->nclasses) return LR_UNKNOWN_CLASS;
  LrClass *k = lr_class(c->lrec, cls);
  if (k && k->has_sup && lr_later(c, &k->sup, k->sup_ref) >= 0) return k->sup;   /* the record's, which it has while it is made */
  if (c->classes[cls].parent >= 0) return c->classes[cls].parent;
  return comp_class_is_module(c, &c->classes[cls]) ? LR_UNKNOWN_CLASS : LR_MAIN;
}
/* The depth bound of the walks along a chain: a chain, with the modules
   mixed into it, never repeats a class or module, and the modules are
   among the program's classes (nclasses), so nclasses + 1 (main) bounds
   every path a walk takes, a superclass step, a mixin or the singleton
   tail alike. A guard against a cycle in a malformed record only; a walk
   under it reaches the chain's end. */
static int lr_chain_bound(Compiler *c) {
  return c->nclasses + 1;
}

/* Did mixin m of a class happen before p (late: in the load phase)?
   ELAB_YES / NO / UNKNOWN; unknown too for one after p that may run
   before it on a body's next run. A mixin in the statement of p's node (a
   body in a value placed at it, lr_nested_body) runs as lr_run_order
   orders it against that node, as an entry there does (lr_last_before);
   one an unplaced body recorded has not run there, as before */
static int lr_mixed_before(Compiler *c, const LrMixin *m, LoadPoint p, int late, int may) {
  const LoadRecord *r = c->lrec;
  int o = late == 1 ? (elab_point_of(c, m->node).region == 0 ? PROG_BEFORE : PROG_UNKNOWN) : elab_cmp(elab_point_of(c, m->node), p);
  if (o == PROG_SAME && !m->unplaced && p.node != m->node && p.node >= 0 && p.node < r->n && r->at[p.node] == p.seq) {   /* (asked at its own call: not yet, as before) */
    int np = 0;
    const int *par = elab_node_parents(c, &np);
    /* (during the registration's walk, the tree's parents: the walk climbs the nodes as the tree holds them, and the
       record made again orders the mixin by the build's) */
    o = lr_run_order_on(c, par ? par : lr_par(c, 1), np, m->node, p.node);
  }
  if (!late && lr_runs_again(c, m->node, p)) return ELAB_UNKNOWN;
  return o == PROG_UNKNOWN ? ELAB_UNKNOWN : o != PROG_BEFORE ? ELAB_NO : may ? ELAB_UNKNOWN : ELAB_YES;
}

/* A builtin mixin has no program class unless a reopening supplies
   a recorded history. An unresolved program module stays unknown. */
static int lr_mixin_class(Compiler *c, LrMixin *m) {
  int cls = lr_later(c, &m->mod, m->ref);
  if (cls >= 0) return cls;
  int mod = elab_mixin_module(c, m);
  if (mod >= 0 && builtin_mixin_module_id(c->classes[mod].name)) return m->mod = mod;
  return mod < LR_MAIN ? mod : cls;
}

/* Is mixin m's module already among cls's ancestors (its singleton's when
   sg) where m runs: ELAB_YES / NO / UNKNOWN. A fact of the mixin, asked
   once and kept: the search it makes reads the earlier mixins' answers in
   turn, so asking again at every search would double the work with each
   mixin. Answers given while the record is made are dropped at its end,
   and every mixin's is asked then (lr_mixin_dups_settle). The search
   starts at depth 0, so the kept answer does not depend on where it was
   first asked; an ask while it runs (modules
   that include each other) answers unknown. The modules its own call
   mixed in ahead of it count too, which the search at the call's point
   does not take as run: `extend M1, M2, M1` extends M1, then M2, and its
   first M1 stays behind M2 (the record holds a call's modules the last
   first). A prepend is a no-op only among the class's earlier prepends (CRuby
   prepends a module the class includes). main's top-level include is an include into Object: its ancestors
   are the program's reopening of Object's; main's extend is its singleton's, whose chain holds the extends. */
static int lr_mixin_dup(Compiler *c, int cls, int sg, LrClass *k, int i) {
  LrMixin *m = &k->mix[i];
  if (lr_mixin_class(c, m) < 0) return ELAB_NO;
  if (!m->dup) {
    m->dup = 1 + ELAB_UNKNOWN;
    LoadPoint p = elab_point_of(c, m->node);
    int o = ELAB_NO, pre = m->kind == LR_PREPEND || m->kind == LR_SG_PREPEND;
    for (int j = 0; j < i && o != ELAB_YES; j++) {
      LrMixin *e = &k->mix[j];
      if (!(pre || e->node == m->node) || e->kind != m->kind || lr_mixin_class(c, e) < 0) continue;
      if (e->mod != m->mod && lr_search(c, e->mod, 0, NULL, m->mod, p, 0, 0, NULL, 0) != ELAB_YES) continue;
      o = cls == lr_core(c->lrec, CORE_STRING) && m->kind == LR_PREPEND && e->node != m->node && e->cond
          ? ELAB_UNKNOWN : ELAB_YES;
    }
    if (o != ELAB_YES && !pre) o = lr_search(c, cls == LR_MAIN && !sg && lr_core(c->lrec, CORE_OBJECT) >= 0 ? lr_core(c->lrec, CORE_OBJECT) : cls, sg, NULL, m->mod, p, 0, 0, NULL, 0);
    m->dup = (unsigned char)(1 + o);
  }
  return m->dup - 1;
}
/* Every mixin's duplicate answer, asked once the record is made: an answer
   given while it was made saw only what was recorded by then, and one left
   to its first ask reads the point map as the table then is, which a pass
   that appends nodes between its asks (ver_entries_build's versions
   readers) has made again for every mixin */
static void lr_mixin_dups_settle(Compiler *c) {
  LoadRecord *r = c->lrec;
  for (int k = 0; k < r->ncls; k++)
    for (int i = 0; i < r->cls[k].nmix; i++) r->cls[k].mix[i].dup = 0;
  for (int k = 0; k < r->ncls; k++)
    for (int i = 0; i < r->cls[k].nmix; i++)
      lr_mixin_dup(c, k - 1, elab_mix_on_singleton(r->cls[k].mix[i].kind), &r->cls[k], i);
  r->anc.ready = 1;   /* (lr_chain_reach's walk reads them) */
}

/* Is a conditional def's first arm (LrDef.arm1) sure to have run at p: on a
   path that runs whenever the program does (lr_path_sure), or run with its
   statement (lr_runs_with_stmt) where p's branch has run that statement
   (lr_stmt_dominates)? */
static int lr_arm_ran(Compiler *c, int arm, LoadPoint p) {
  if (elab_cmp(elab_point_of(c, arm), p) != PROG_BEFORE) return 0;
  return lr_path_sure(c, arm) || (lr_runs_with_stmt(c, arm) && lr_stmt_dominates(c->lrec, arm, p));
}

/* One ancestor's part of the search of `name` (or of module `mod`): cls's
   prepends (the last first), its own entries, its includes (the last
   first); a singleton's prepends, own methods and extends. ELAB_YES found,
   LR_STOP an undef stops the search there, ELAB_NO go on to the next,
   ELAB_UNKNOWN for a class the record does not hold (lr_class) and for a
   method sure to be there whose version the record cannot name;
   *unsure is set where an entry or a mixin may have happened. how: with
   LR_SHADOW, not the includes or extends; with LR_MIXIN_STOPS, a mixin's
   undef stops the search too (LR_STOP), as in CRuby. Without it the search
   goes on past a mixin's undef: the method table's copy of the module's
   method holds no undef, and a call on an instance keeps the table's
   target, so a stop there would bind that copy where an ancestor's method,
   the search's answer past it, binds now. */
enum { LR_SHADOW = 1, LR_MIXIN_STOPS = 2, LR_AFTER_MAIN = 4 };
static int lr_search_mix(Compiler *c, int cls, int sg, LrClass *k, int i, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth, int *unsure, unsigned how);
static int lr_search_one(Compiler *c, int cls, int sg, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth, int *unsure, unsigned how) {
  LrClass *k = lr_class(c->lrec, cls);
  if (!k) return ELAB_UNKNOWN;
  for (int pass = 0; pass < (how & LR_SHADOW ? 2 : 3); pass++) {   /* prepends, own, includes or extends */
    if (pass == 1) {
      /* (Object's own table holds main's top-level entries with its own,
         the later answering: lr_table_twin; main's own step, which
         follows, reads main's alone) */
      const LrHist *h = name ? lr_hist(c->lrec, cls, sg, name, 0) : NULL;
      /* (with no entry of Object's own, main's are the table's: they
         stand ahead of the modules Object includes) */
      if (name && !h && !sg && cls >= 0 && cls == lr_core(c->lrec, CORE_OBJECT) && !(how & LR_AFTER_MAIN)) h = lr_hist(c->lrec, LR_MAIN, 0, name, 0);
      const LrDef *v = NULL;
      int o = name ? lr_own(c, h, cls >= 0 ? lr_table_twin(c, h) : NULL, p, late, vis, &v) : ELAB_NO;
      if (out && v) *out = v;
      /* (a conditional def's dispatcher stands after its last arm, but the
         method is there once an arm has run: from the first arm's point on a
         none is not the answer; where that arm is sure to have run at p
         (lr_arm_ran) and nothing of the history's stands before p, the
         method is there and the search ends at it, which of the arms'
         versions unknown: what lies behind it answers no call) */
      for (int i = 0; o == ELAB_NO && h && i < h->n; i++)
        if (h->v[i].arm1 && elab_cmp(elab_point_of(c, h->v[i].arm1), p) != PROG_AFTER) {
          if (!v && lr_arm_ran(c, h->v[i].arm1, p)) return ELAB_UNKNOWN;
          o = ELAB_UNKNOWN;
        }
      if (o == ELAB_YES || o == LR_STOP) return o;
      if (o == ELAB_UNKNOWN && !*unsure) *unsure = 1;   /* (the grade only rises: 2 stays) */
      continue;
    }
    for (int i = k ? k->nmix - 1 : -1; i >= 0; i--) {
      int want = sg ? (pass == 0 ? LR_SG_PREPEND : LR_EXTEND) : pass == 0 ? LR_PREPEND : LR_INCLUDE;
      int o = k->mix[i].kind == want ? lr_search_mix(c, cls, sg, k, i, name, mod, p, late, vis, out, depth, unsure, how) : ELAB_NO;
      if (o != ELAB_NO) return o;
    }
  }
  return ELAB_NO;
}

static int lr_may_not_have_run(Compiler *c, const LrDef *v, LoadPoint p);
static int lr_ready(Compiler *c, LoadPoint p);
static int lr_opaque_may_define(Compiler *c, int k);
/* Does alias node an, which makes `made` from `old`, copy a method of the
   program's: one the walk has placed in a class body or at the top level
   (its version, by its node: the class and side it ran on), where old's
   lookup finds, in that class's own table, a def, a define_method, an
   attr form's method or an alias of the program's that is sure to have
   run there (or none at all: the alias raises and makes no method)? The
   class's own table comes ahead of any builtin of old's in its ancestors,
   so such an alias copies none, whatever core class has one; a call of
   `made` runs what old's methods of the program's do. One found further
   up the chain may stand behind a core class's builtin of the name
   (`class Reg < Hash` with a top-level `def []`), and a prepended module
   ahead of the table may be a core module that has it: neither is one. */
static int lr_alias_copies_program(Compiler *c, int an, const char *made, const char *old) {
  LoadRecord *r = c->lrec;
  if (an < 0 || an >= c->node_cap || !made || !old) return 0;
  int cls = c->node_cbody[an];
  if (cls < LR_MAIN) return 0;
  const LrDef *v = NULL;
  int sg = -1;
  for (int s = 0; s < 2; s++) {
    const LrHist *h = lr_hist(r, cls, s, made, 0);
    for (int j = 0; h && j < h->n; j++)
      if (h->v[j].node == an && h->v[j].kind == LR_ALIAS) {
        if (v) return 0;   /* (on both sides: not one place) */
        v = &h->v[j]; sg = s;
      }
  }
  if (!v || v->unplaced || v->body || !v->target || !sp_streq(v->target, old)) return 0;
  if (v->absent) return 1;
  LrClass *k = lr_class(r, cls);
  if (!k) return 0;
  for (int i = 0; i < k->nmix; i++)
    if (k->mix[i].kind == (sg ? LR_SG_PREPEND : LR_PREPEND)) return 0;
  LoadPoint ap = elab_point_of(c, an);
  if (!lr_ready(c, ap)) return 0;
  /* (code the record cannot follow, run on the class before the alias, may
     have taken the def out: a removal makes no method another check sees) */
  if (elab_opaque_before(c, cls, ap) != ELAB_NO && lr_opaque_may_define(c, cls)) return 0;
  const LrDef *d = NULL;
  int unsure = 0, o = lr_search_one(c, cls, sg, old, -1, ap, ap.region < 0, 0, &d, 0, &unsure, LR_SHADOW);
  if (unsure || o != ELAB_YES || !d || lr_may_not_have_run(c, d, ap)) return 0;
  return d->kind == LR_DEF || d->kind == LR_DEFINE_METHOD || d->kind == LR_READER || d->kind == LR_WRITER || d->kind == LR_ALIAS;
}

static int lr_builtin_mod_id(int id) {
  if (id >= LR_MAIN) return 0;
  for (int k = 0; builtin_class_at(k); k++)
    if (builtin_class_at(k)->id == id) return 1;
  return 0;
}
/* ...the name of the builtin mixin module (Comparable, Enumerable, Kernel, Math) of that id; NULL for any other */
static const char *lr_builtin_mixin_name(int id) {
  if (id >= LR_MAIN) return NULL;
  for (int k = 0; builtin_class_at(k); k++)
    if (builtin_class_at(k)->id == id) return builtin_mixin_module_id(builtin_class_at(k)->name) ? builtin_class_at(k)->name : NULL;
  return NULL;
}
/* Does builtin mixin module bn (lr_builtin_mixin_name), one the program does not reopen, lack method `name`: CRuby's
   core gives it none of that name, so it holds no version of it, and a mixin of it moves no call of the name */
static int lr_builtin_mixin_lacks(const char *bn, const char *name) {
  return bn && name && core_method_vis(bn, name, 1, NULL) == 0;
}

static int lr_is_unreopened_builtin_mod_ref(Compiler *c, int ref) {
  NodeKind k = ref >= 0 ? nt_kind(c->nt, ref) : NK_NilNode;
  if (!nt_is_const_ref_kind(k)) return 0;
  if (const_node_class_index(c, ref) >= 0) return 0;
  int mod = elab_module_named(c, key_name(c, ref));
  if (const_path_builtin_other(c, ref, mod)) return 0;
  return lr_builtin_mod_id(mod);
}
/* ...and the name of the builtin mixin module (lr_builtin_mixin_name) the mixin argument ref names, where the
   program does not reopen it; NULL for any other */
static const char *lr_unreopened_builtin_mixin_ref(Compiler *c, int ref) {
  NodeKind k = ref >= 0 ? nt_kind(c->nt, ref) : NK_NilNode;
  if (!nt_is_const_ref_kind(k)) return NULL;
  int mod = elab_module_named(c, key_name(c, ref));
  if (const_path_builtin_other(c, ref, mod)) return NULL;
  return lr_builtin_mixin_name(mod);
}
/* Does owner k's opaque history hold code that may define (LR_OPAQUE_DEFINES) method `name`? A mixin of builtin
   modules the program does not reopen is opaque, as the record holds no class of them, but defines only their core
   methods: one whose every module is such a module lacking the name (lr_builtin_mixin_lacks) or one of the program's,
   which the record holds as a mixin, defines no method of the name. */
static int lr_opaque_defines_name(Compiler *c, int k, const char *name) {
  const LrHist *op = lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
  for (int j = 0; op && j < op->n; j++) {
    if (op->v[j].vis != LR_OPAQUE_DEFINES) continue;
    int node = op->v[j].node;
    const char *nm = node >= 0 && nt_kind(c->nt, node) == NK_CallNode ? nt_str(c->nt, node, "name") : NULL;
    if (nm && is_mixin_call(nm)) {
      int ac;
      const int *av = nt_call_args(c->nt, node, &ac);
      int ok = ac > 0;
      for (int q = 0; q < ac && ok; q++) {
        const char *bn = lr_unreopened_builtin_mixin_ref(c, av[q]);
        ok = bn ? lr_builtin_mixin_lacks(bn, name) : lr_class_ref_at(c, av[q], NULL) >= 0;
      }
      if (ok) continue;
    }
    return 1;
  }
  return 0;
}
static int lr_mixin_class(Compiler *c, LrMixin *m);
/* Is mixin m's module a builtin one the program does not reopen that lacks method `name` (lr_builtin_mixin_lacks)? */
static int lr_mixin_lacks(Compiler *c, LrMixin *m, const char *name) {
  int mc = name ? lr_mixin_class(c, m) : 0;
  return mc < 0 && lr_builtin_mixin_lacks(lr_builtin_mixin_name(mc), name);
}

/* One mixin k->mix[i] of cls's search (lr_search_one's step per mixin): its module's part of the search, ELAB_YES or
   LR_STOP where the mixin has run and answers, else ELAB_NO with *unsure raised where it may have run */
static int lr_search_mix(Compiler *c, int cls, int sg, LrClass *k, int i, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth, int *unsure, unsigned how) {
  LrMixin *m = &k->mix[i];
  int b = lr_mixed_before(c, m, p, late, elab_mixin_may(c, m));
  if (b == ELAB_NO) return ELAB_NO;
  /* a module already among the ancestors where the mixin runs (an
     earlier mixin's, the superclass's) stays where it is */
  int dup = lr_mixin_dup(c, cls, sg, k, i);
  if (dup == ELAB_YES) return ELAB_NO;
  if (dup == ELAB_UNKNOWN && !*unsure) *unsure = 1;
  /* (a module's search is its own step, as it has no superclass; with
     LR_MIXIN_STOPS it keeps an undef's stop, which lr_search's end drops) */
  int mc = lr_mixin_class(c, m);
  /* an unreopened builtin module (Comparable, Enumerable, Kernel, Math) cannot
     be or include a program module, nor has a method its core one lacks */
  int o = mc < 0 ? (!name && mod >= 0 && lr_builtin_mod_id(mc) ? ELAB_NO
                    : lr_builtin_mixin_lacks(lr_builtin_mixin_name(mc), name) ? ELAB_NO : ELAB_UNKNOWN)
        : !name && m->mod == mod ? ELAB_YES
        : !(how & LR_MIXIN_STOPS) ? lr_search(c, m->mod, 0, name, mod, p, late, vis, out, depth + 1)
        : depth >= lr_chain_bound(c) ? ELAB_UNKNOWN
        : lr_search_one(c, m->mod, 0, name, mod, p, late, vis, out, depth + 1, unsure, LR_MIXIN_STOPS);
  if ((o == ELAB_YES || o == LR_STOP) && b == ELAB_YES) return o;
  /* (2: a mixin that may not have run holds the name: not a core module's, whose entries it cannot read) */
  if (o != ELAB_NO) *unsure = *unsure == 2 || o == ELAB_YES || o == LR_STOP ? 2 : 1;
  return ELAB_NO;
}

/* Where a singleton's chain ends, the search goes on into instance
   methods: a class's singleton into Class's, then Module's, Object's
   (main's top level's among them) and Kernel's; a module's from Module's;
   main's own singleton from Object's. Each is the program's reopening of
   that class as registered so far (Class's is
   comp_core_class(c, CORE_CLASS_REOPEN)): the histories it searches have no
   entry before its header. The tail goes on to BasicObject's, which only the
   walk of the whole chain (lr_walk) reads. */
enum { LR_TAIL_N = 6 };
static int lr_sg_tail_of(Compiler *c, int cls, int tail[LR_TAIL_N]) {   /* where in tail cls's starts */
  const LoadRecord *r = c->lrec;
  int reopen = comp_core_class(c, CORE_CLASS_REOPEN);   /* (-1 with none: not main's) */
  tail[0] = reopen >= 0 ? reopen : LR_UNKNOWN_CLASS, tail[1] = lr_core(r, CORE_MODULE), tail[2] = lr_core(r, CORE_OBJECT);
  tail[3] = LR_MAIN, tail[4] = lr_core(r, CORE_KERNEL), tail[5] = lr_core(r, CORE_BASIC_OBJECT);
  return cls == LR_MAIN ? 2 : cls >= 0 && comp_class_is_module(c, &c->classes[cls]) ? 1 : 0;
}
/* ...for a hook the core defines on Class or Module (is_module_hook_name)
   only up to where Object's begin (tail[2]): theirs stand before Object's,
   and before main's top level's, which a `def inherited` there does not
   shadow */
static int lr_sg_tail_end(const char *name) {
  return name && is_module_hook_name(name) ? 2 : 5;
}
static int lr_sg_tail(Compiler *c, int cls, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth, int *unsure) {
  int tail[LR_TAIL_N];
  for (int i = lr_sg_tail_of(c, cls, tail), end = lr_sg_tail_end(name); i < end; i++) {
    int t = tail[i];
    if (t < LR_MAIN || (t == LR_MAIN && lr_sg_tail_end(name) < 5)) continue;
    if (!name && t == mod) return ELAB_YES;
    int o = lr_search_one(c, t, 0, name, mod, p, late, vis, out, depth + 1, unsure, 0);
    if (o != ELAB_NO) return o;
  }
  return ELAB_NO;
}

/* The search of `name` (or, with name NULL, of module `mod`) along cls's
   ancestors at p (lr_search_one for each), then its superclass; for a
   singleton, the superclass's singleton, and where that chain ends the
   instance methods every singleton's ancestors end in (lr_sg_tail). With
   vis, an ancestor's visibility change of the name is found as well, for
   the visibility it gives. */
static int lr_search_found(Compiler *c, int cls, int sg, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth, int *unsure_out) {
  /* the superclass steps are a loop, not a call each: a chain is as deep as
     the program makes it, and the native stack is not */
  int unsure = 0, o, oc = !sg && cls != LR_MAIN ? lr_core(c->lrec, CORE_OBJECT) : -1, obj_seen = 0;
  for (;; depth++) {
    if (depth > lr_chain_bound(c) || cls < LR_MAIN) { o = ELAB_UNKNOWN; break; }
    if (!name && cls == mod && !sg) { o = ELAB_YES; break; }
    if (cls == oc) obj_seen = 1;
    if ((o = lr_search_one(c, cls, sg, name, mod, p, late, vis, out, depth, &unsure, 0)) != ELAB_NO) break;
    /* main's top level ends the chain of a class that reaches Object by no superclass: the modules Object includes
       follow it (a search that starts at main asks main's own) */
    if (cls == LR_MAIN && oc >= 0 && !obj_seen) {
      o = lr_search_one(c, oc, sg, name, mod, p, late, vis, out, depth, &unsure, LR_AFTER_MAIN);
      if (o != ELAB_NO) break;
    }
    /* a class's chain ends at Object, whose methods main's top level
       defines (main's own singleton is not Object's) */
    int sup = lr_super(c, cls);
    if (sg && sup == LR_MAIN) sup = LR_UNKNOWN_CLASS;
    if (sup < LR_MAIN) { o = sg ? lr_sg_tail(c, cls, name, mod, p, late, vis, out, depth, &unsure) : ELAB_NO; break; }
    cls = sup;
  }
  if (o == LR_STOP) o = ELAB_NO;
  *unsure_out = unsure;
  return o;
}
/* (what it finds past the parts it cannot place, *unsure_out raised by
   those: ELAB_NO there means the chain may hold no version at p) */
static int lr_search(Compiler *c, int cls, int sg, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth) {
  int unsure, o = lr_search_found(c, cls, sg, name, mod, p, late, vis, out, depth, &unsure);
  return unsure ? ELAB_UNKNOWN : o;
}

/* Does a call of `name` on class cls at p find a class method of the
   program's: the class's own singleton methods or its extends', then its
   superclasses' (not the instance methods of Class, Module, Object and
   Kernel every singleton chain ends in)? *out: the definition it finds. */
static int lr_sg_chain_find(Compiler *c, int cls, const char *name, LoadPoint p, const LrDef **out, int *found) {
  for (int d = 0; cls >= 0 && d <= lr_chain_bound(c); d++) {
    int unsure = 0, o = lr_search_one(c, cls, 1, name, -1, p, 0, 0, out, d, &unsure, 0);
    if (o == LR_STOP) return ELAB_NO;
    if (o == ELAB_YES && found) *found = cls;
    if (o == ELAB_YES) return unsure ? ELAB_UNKNOWN : ELAB_YES;
    if (o == ELAB_UNKNOWN || unsure) return ELAB_UNKNOWN;
    int sup = lr_super(c, cls);
    if (sup < 0) return ELAB_NO;
    cls = sup;
  }
  return ELAB_UNKNOWN;
}
/* The chain of a class (its singleton's when sg), in lookup order, one walk for every reader of it (lr_search's
   order): on each class, its prepends', its own, its includes' or extends' (a module's own list in turn); then its
   superclass's; and where a singleton's chain ends, the instance methods of lr_sg_tail's classes, each one's own
   (main's own singleton: Object's, main's top level's, Kernel's). A reader is a visitor: own is asked each owner's own
   methods, mixin each mixin whose module the record holds no class of, builtin a class whose chain goes on in a
   builtin (the program's reopening of a core class, a record class, a class naming a builtin superclass; NULL: the
   record's superclass goes on), unsure a mixin whose module may already be among the ancestors (NULL: walked as it is),
   done the end of a class's or singleton's chain, past the tail. The chain's end is
   CRuby's core classes one at a time, each one's program reopening and then that class's own table: a singleton's
   Class, Module, Object (main's top level with it), Kernel, BasicObject, an instance's Object, Kernel, BasicObject.
   core (NULL: the reopenings only) is asked each one's own table, by CORE_*, right after its reopening. A visitor
   returns 0 to go on, else the walk ends with its code; the walk answers -1 where a class is not the record's or the
   chain is longer than it can be. tail_end: how much of the singleton tail is read (lr_sg_tail_end, LR_TAIL_N: all).
   enter (NULL: every one) is asked before a mixin's module is walked, with the depth its chain starts at: nonzero
   leaves that module out (a reader that has walked it from there or deeper already). */
static int lr_hist_versions(Compiler *c, const LrHist *h, ElabVersion *out, int n, int cap);
enum { LR_W_STOP = 1, LR_W_END = 2 };
typedef struct LrWalker {
  int (*own)(void *ud, int cls, int sg);
  int (*mixin)(void *ud, int cls, int ref);
  int (*builtin)(void *ud, int cls, int sg);
  int (*done)(void *ud, int cls, int sg);
  int (*core)(void *ud, int core);
  int (*unsure)(void *ud, int cls, int ref);
  int tail_end;
  int (*enter)(void *ud, int mod, int depth);
  int (*skip)(void *ud, int cls, const LrMixin *m);   /* a mixin to leave out of the walk (NULL: none) */
} LrWalker;
static int lr_walk(Compiler *c, const LrWalker *w, void *ud, int cls, int sg, int depth);
/* mixin i of cls (class record k): nothing where its module is already among the ancestors (CRuby's no-op re-include,
   lr_mixin_dup as lr_search_one asks it), the visitor's unsure step (if it has one) where that is unknown; else its module's chain, or
   the visitor's mixin step for a module the record holds no class of */
static int lr_walk_mixin(Compiler *c, const LrWalker *w, void *ud, int cls, int sg, LrClass *k, int i, int depth) {
  LrMixin *m = &k->mix[i];
  int dup = lr_mixin_dup(c, cls, sg, k, i), mod, rc;
  if (dup == ELAB_YES) return 0;
  if (w->skip && w->skip(ud, cls, m)) return 0;
  if (dup == ELAB_UNKNOWN && w->unsure && (rc = w->unsure(ud, cls, m->ref))) return rc;
  if ((mod = lr_later(c, &m->mod, m->ref)) < 0) return w->mixin(ud, cls, m->ref);
  return w->enter && w->enter(ud, mod, depth + 1) ? 0 : lr_walk(c, w, ud, mod, 0, depth + 1);
}
/* the mixins of one kind a class holds, latest first: pass 0 its prepends (a singleton's), 2 its includes (extends) */
static int lr_walk_mixins(Compiler *c, const LrWalker *w, void *ud, int cls, int sg, int pass, int depth) {
  LrClass *k = lr_class(c->lrec, cls);
  for (int i = k ? k->nmix - 1 : -1; i >= 0; i--) {
    int want = sg ? (pass == 0 ? LR_SG_PREPEND : LR_EXTEND) : pass == 0 ? LR_PREPEND : LR_INCLUDE, rc;
    if (k->mix[i].kind == want && (rc = lr_walk_mixin(c, w, ud, cls, sg, k, i, depth))) return rc;
  }
  return 0;
}
static int lr_walk_one(Compiler *c, const LrWalker *w, void *ud, int cls, int sg, int depth) {
  int rc;
  if (depth > lr_chain_bound(c) || !lr_class(c->lrec, cls)) return -1;
  if ((rc = lr_walk_mixins(c, w, ud, cls, sg, 0, depth)) || (rc = w->own(ud, cls, sg))) return rc;   /* prepends, own, includes or extends, as lr_search */
  return lr_walk_mixins(c, w, ud, cls, sg, 2, depth);
}
/* Object's methods are one table: the program's reopening of Object and main's top level define into it (own is asked
   each, the reopening first). Object's step is its reopening's prepends (a top-level `prepend` does not exist), that
   table, then the includes of the reopening and of main (a top-level include is an include into Object), latest first
   in the record's order of the two statements (elab_order; the visitor's mixin step answers where it has none). main
   (0: not) is read only when the tail reads that far. */
static int lr_object_table(Compiler *c, int cls) {
  return cls == LR_MAIN || (cls >= 0 && cls == lr_core(c->lrec, CORE_OBJECT));
}
static int lr_next_include(const LrClass *k, int i) {
  while (k && i >= 0 && k->mix[i].kind != LR_INCLUDE) i--;
  return k ? i : -1;
}
static int lr_walk_object(Compiler *c, const LrWalker *w, void *ud, int main, int depth) {
  int o = lr_core(c->lrec, CORE_OBJECT), rc;
  LrClass *ko = o >= 0 ? lr_class(c->lrec, o) : NULL, *km = main ? lr_class(c->lrec, LR_MAIN) : NULL;
  if (depth > lr_chain_bound(c)) return -1;
  if (o >= 0 && ((rc = lr_walk_mixins(c, w, ud, o, 0, 0, depth)) || (rc = w->own(ud, o, 0)))) return rc;
  if (main && (rc = w->own(ud, LR_MAIN, 0))) return rc;
  for (int i = lr_next_include(ko, ko ? ko->nmix - 1 : -1), j = lr_next_include(km, km ? km->nmix - 1 : -1); i >= 0 || j >= 0;) {
    int ord = i < 0 ? PROG_BEFORE : j < 0 ? PROG_AFTER : elab_order(c, ko->mix[i].node, km->mix[j].node);
    if (ord == PROG_UNKNOWN && (rc = w->mixin(ud, LR_MAIN, km->mix[j].ref))) return rc;   /* (no order of the two: the visitor's step) */
    if (ord == PROG_BEFORE) {
      if ((rc = lr_walk_mixin(c, w, ud, LR_MAIN, 0, km, j, depth))) return rc;
      j = lr_next_include(km, j - 1);
    }
    else {
      if ((rc = lr_walk_mixin(c, w, ud, o, 0, ko, i, depth))) return rc;
      i = lr_next_include(ko, i - 1);
    }
  }
  return 0;
}
/* the core class whose own table follows tail[i] (-1: none; main's top level is Object's: tail[LR_TAIL_MAIN] is no step) */
enum { LR_TAIL_OBJECT = 2, LR_TAIL_MAIN = 3 };
static int lr_tail_core(int i) {
  switch (i) {
    case 0: return CORE_CLASS;
    case 1: return CORE_MODULE;
    case LR_TAIL_OBJECT: return CORE_OBJECT;
    case 4: return CORE_KERNEL;
    case 5: return CORE_BASIC_OBJECT;
    default: return -1;
  }
}
static int lr_walk(Compiler *c, const LrWalker *w, void *ud, int cls, int sg, int depth) {
  int sup, tail[LR_TAIL_N], rc;
  for (;; depth++, cls = sup) {   /* (the superclass steps a loop, as lr_search's) */
    if (w->core && !sg && lr_object_table(c, cls)) break;   /* (Object's step is the tail's) */
    if (depth > lr_chain_bound(c) || (rc = lr_walk_one(c, w, ud, cls, sg, depth))) return rc ? rc : -1;
    if (w->builtin && (rc = w->builtin(ud, cls, sg))) return rc;
    sup = lr_super(c, cls);
    if (sg && sup == LR_MAIN) sup = LR_UNKNOWN_CLASS;
    if (sup < LR_MAIN) break;
  }
  int ends = sg || !(cls >= 0 && comp_class_is_module(c, &c->classes[cls]));   /* (a module's instance chain has no end) */
  if (ends && (sg || w->core)) {
    int first = lr_sg_tail_of(c, cls, tail);
    for (int i = sg ? first : LR_TAIL_OBJECT; i < w->tail_end; i++) {
      if (i == LR_TAIL_MAIN) continue;
      rc = i == LR_TAIL_OBJECT ? lr_walk_object(c, w, ud, w->tail_end > LR_TAIL_MAIN, depth + 1) : tail[i] >= LR_MAIN ? lr_walk_one(c, w, ud, tail[i], 0, depth + 1) : 0;
      if (rc || (w->core && lr_tail_core(i) >= 0 && (rc = w->core(ud, lr_tail_core(i))))) return rc;
    }
  }
  return w->done && ends ? w->done(ud, cls, sg) : 0;
}
/* the versions of `name` along a chain: the visitor that collects them */
typedef struct { Compiler *c; const char *name; ElabVersion *out; int n, cap; } LrVers_;
static int lr_vv_own(void *ud, int cls, int sg) {
  LrVers_ *v = ud;
  v->n = lr_hist_versions(v->c, lr_hist(v->c->lrec, cls, sg, v->name, 0), v->out, v->n, v->cap);
  return v->n < 0 ? LR_W_STOP : 0;
}
static int lr_vv_mixin(void *ud, int cls, int ref) {
  LrVers_ *v = ud;
  int core = -1;
  (void)elab_class_ref_at(v->c, ref, &core);
  /* (Kernel, which the row of the name answers, ends the versions: nothing behind it is found, where it surely runs) */
  const LrClass *kc = lr_class(v->c->lrec, cls);
  int sure = 1;
  for (int j = 0; kc && j < kc->nmix; j++) if (kc->mix[j].ref == ref && elab_mixin_may_not_run(&kc->mix[j])) sure = 0;
  if (core == CORE_KERNEL && sure && v->name && bop_kernel_answers(v->name, -1, 0)) return LR_W_STOP;
  /* (a builtin module the program does not reopen and that lacks the name holds no version of it: the versions go
     on behind it) */
  if (lr_builtin_mixin_lacks(lr_unreopened_builtin_mixin_ref(v->c, ref), v->name)) return 0;
  v->n = -1;
  return LR_W_STOP;
}
static int lr_chain_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap) {
  LrVers_ v = { c, name, out, 0, cap };
  LrWalker w = { lr_vv_own, lr_vv_mixin, NULL, NULL, NULL, NULL, lr_sg_tail_end(name), NULL };
  /* (main's top level and Object's reopening are one table, with the
     includes of both behind it: Object's step, asked of either) */
  if (!sg && lr_object_table(c, cls)) return lr_walk_object(c, &w, &v, 1, 0) < 0 || v.n < 0 ? -1 : v.n;
  return lr_walk(c, &w, &v, cls, sg, 0) < 0 || v.n < 0 ? -1 : v.n;
}
/* The program's reopening of builtin class or module name: its record
   class, LR_UNKNOWN_CLASS for one the record holds no class of */
static int lr_reopening_of(const LoadRecord *r, const char *name) {
  int slot = builtin_core_class_slot(name);
  return slot >= 0 ? lr_core(r, slot) : LR_UNKNOWN_CLASS;
}
/* The visitor of lr_reopen_answers: a class holds the name when the record
   keeps any entry of it for the class, placed or not and of any kind (a
   def, a visibility word, an alias, an undef), or the class's body ran code
   that may define anything (lr_opaque_defines) */
static int lr_ro_own(void *ud, int cls, int sg) {
  LrVers_ *v = ud;
  return lr_hist(v->c->lrec, cls, sg, v->name, 0) || lr_opaque_defines(v->c->lrec, cls) ? LR_W_STOP : 0;
}
/* Can the program's reopenings answer `name` on a value of builtin class
   cls ahead of the builtin's method: does the reopening of an ancestor of
   cls, up to the first one whose own table holds the name, hold an entry
   for it (placed or not, any kind), may it define anything, or mix in a
   module that may, or is it one the record holds no class of? Object's
   reopening is such an ancestor; main's top level, which defines into the
   same table, is read where the call is bound (lr_target_runs_block). An
   empty reopening (`class Object; end`), or one that holds other names,
   leaves the builtin's answer. Before the record is made every reopening
   counts, as it did. */
static int lr_reopen_answers(Compiler *c, const char *cls, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !r->nreopens) return 0;
  if (!r->recorded || !cls || !name) return 1;
  const char *a;
  for (int i = 0; (a = builtin_ancestor_at(cls, i)); i++) {
    if (lr_reopened(r, a)) {
      int k = lr_reopening_of(r, a);
      LrVers_ v = { c, name, NULL, 0, 0 };
      LrWalker w = { lr_ro_own, lr_vv_mixin, NULL, NULL, NULL, NULL, LR_TAIL_N, NULL };
      if (k < LR_MAIN || lr_walk_one(c, &w, &v, k, 0, 0)) return 1;
    }
    if (builtin_owns_instance_method(a, name)) return 0;
  }
  return 0;
}
typedef struct { int walk, depth; } LrShadowVisit;
typedef struct { Compiler *c; LrShadowVisit *modules; int walk; const char *name; } LrShadowWalk;

/* A deeper visit still matters: its descendants can reach the walk's bound. */
static int lr_shadow_enter(void *ud, int mod, int depth) {
  LrShadowWalk *x = ud;
  if (mod + 1 >= x->c->lrec->ncls) return 0;
  LrShadowVisit *seen = &x->modules[mod + 1];
  if (seen->walk == x->walk && seen->depth >= depth) return 1;
  *seen = (LrShadowVisit){ x->walk, depth };
  return 0;
}

/* Any method-table change on the chain counts, including an undef of
   the builtin. The call need not have a unique load point: an earlier or
   later version, or one brought by a conditional mixin, can matter. */
static int lr_shadow_own(void *ud, int cls, int sg) {
  LrShadowWalk *x = ud;
  Compiler *c = x->c;
  LoadRecord *r = c->lrec;
  if (lr_hist(r, cls, sg, x->name, 0)) return LR_W_STOP;
  if (!is_autoload_name(x->name)) return lr_opaque_defines(r, cls);
  const LrClass *k = lr_class(r, cls);
  if (k && (k->auto_computed & (1u << sg))) return LR_W_STOP;
  const LrHist *op = lr_hist(r, LR_KEY_OPAQUE, lr_const_owner(cls), "", 0);
  for (int j = 0; op && j < op->n; j++) {
    int node = op->v[j].node;
    if (op->v[j].vis == LR_OPAQUE_DEFINES &&
        (node < 0 || node >= r->nauto_forms || !(r->auto_forms[node] & LR_AUTO_COMPUTED))) return LR_W_STOP;
  }
  return 0;
}

static int lr_shadow_mixin(void *ud, int cls, int ref) { (void)ud; (void)cls; (void)ref; return LR_W_STOP; }

static int lr_shadow_core(LrShadowWalk *x, const LrWalker *w, int core, int sg) {
  int cls = comp_core_class(x->c, core);
  return cls >= 0 && lr_walk_one(x->c, w, x, cls, sg, 0);
}

static int lr_shadow_chain(LrShadowWalk *x, int cls, int object, int own_singleton) {
  Compiler *c = x->c;
  LrWalker w = { .own = lr_shadow_own, .mixin = lr_shadow_mixin, .tail_end = LR_TAIL_N, .enter = lr_shadow_enter };
  if (own_singleton) return lr_walk_one(c, &w, x, cls, 1, 0);
  if (lr_chain_open(c, cls) || lr_walk(c, &w, x, cls, 1, 0)) return 1;
  /* An unreopened Object has no record class. Start at main, then
     account for the missing part of the class object's chain. */
  if (object && lr_shadow_core(x, &w, CORE_MODULE, 0)) return 1;
  /* Class objects also reach Object and BasicObject's singletons. */
  if (!object && (cls == LR_MAIN || comp_class_is_module(c, &c->classes[cls]))) return 0;
  return lr_shadow_core(x, &w, CORE_CLASS_REOPEN, 0) || lr_shadow_core(x, &w, CORE_OBJECT, 1) || lr_shadow_core(x, &w, CORE_BASIC_OBJECT, 1);
}

int elab_autoload_shadow(Compiler *c, int id) {
  LoadRecord *r = c->lrec;
  if (!r->auto_owner) {
    if (!lr_named(c, "autoload")) return ELAB_NO;
    int recv = nt_ref(c->nt, id, "receiver");
    NodeKind k = recv < 0 ? NK_SelfNode : nt_kind(c->nt, recv);
    if (k == NK_SelfNode) return ELAB_YES;
    int core;
    return lr_class_ref_at(c, recv, &core) >= LR_MAIN || core >= 0 ? ELAB_YES : ELAB_UNKNOWN;
  }
  int owner = id < r->nauto_owner ? r->auto_owner[id] : 0;
  if (!owner || owner == LR_AUTO_UNKNOWN) return ELAB_UNKNOWN;
  if (owner == LR_AUTO_SHADOWED || r->auto_unknown || r->names_any) return ELAB_YES;
  return ELAB_NO;
}

/* Settle the candidates against the record made without registrations.
   A source form the record did not account for has an unknown owner.
   Only retained registrations get histories in the subsequent record. */
static void lr_autoload_settle(Compiler *c) {
  LoadRecord *r = c->lrec;
  for (int i = 0; !r->names_any && i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < LR_MAIN || !is_autoload_name(h->name)) continue;
    const LrClass *k = lr_class(r, h->a);
    if (k && k->unheld && !h->b) r->auto_unknown = 1;
    for (int j = 0; j < h->n; j++) {
      int node = h->v[j].node;
      if (node >= 0 && node < r->nauto_forms) r->auto_forms[node] |= LR_AUTO_HELD;
    }
  }
  for (int i = 0; !r->auto_unknown && i < r->nauto_forms; i++)
    if (r->auto_forms[i] == LR_AUTO_FORM) r->auto_unknown = 1;
  for (int i = 0; !r->auto_unknown && !r->names_any && i < r->ncls; i++)
    if (r->cls[i].unheld && (r->cls[i].auto_computed & 1)) r->auto_unknown = 1;
  unsigned long long work = nt_work_now();
  LrShadowWalk x = { .c = c, .name = "autoload" };
  for (int i = 0; !r->auto_unknown && !r->names_any && i < r->nauto_owner; i++) {
    int owner = r->auto_owner[i];
    if (owner <= 0 && owner != LR_AUTO_OBJECT) continue;
    if (!x.modules) {
      x.modules = sp_xcalloc((size_t)r->ncls, sizeof *x.modules);
    }
    x.walk = i + 1;
    int object = owner == LR_AUTO_OBJECT;
    if (lr_shadow_chain(&x, object ? LR_MAIN : owner - 2, object, 0)) r->auto_owner[i] = LR_AUTO_SHADOWED;
  }
  free(x.modules);
  nt_work_step("elab_autoload_chain", work);

  r->auto_pending = 0;
  lr_autoload_filter(c);
  free(r->auto_forms);
  r->auto_forms = NULL;
  r->nauto_forms = 0;
}

/* lr_reopen_answers for other files: may the program's reopenings answer
   name on a value of builtin class cls ahead of the builtin's method? Read
   from the load record, so it follows a reopening of an ancestor, a mixin
   and the version that runs; cplan_builtin_overridden asks the nearby
   question of the method candidates by name (a class named cls, a module a
   prepend or an extend can put ahead), with no versions. */
int elab_reopen_answers(Compiler *c, const char *cls, const char *name) {
  return lr_reopen_answers(c, cls, name);
}
/* Does a reopening of a builtin the program makes hold a method entry or a
   mixin, which a builtin's call of a hook may reach (or is it one the
   record holds no class of)? Before the record is made every reopening
   counts. */
static int lr_reopens_hold_methods(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->nreopens) return 0;
  if (!r->recorded) return 1;
  for (int i = 0; i < r->nreopens; i++) {
    int k = lr_reopening_of(r, r->reopens[i]), n0 = 0, n1 = 0;
    const LrClass *kc = k >= LR_MAIN ? lr_class(r, k) : NULL;
    if (!kc || kc->nmix) return 1;
    elab_class_surface(c, k, 0, &n0);
    elab_class_surface(c, k, 1, &n1);
    if (n0 || n1) return 1;
  }
  return 0;
}
/* the number of version v of history h in its cell: its place among h's
   versions, or where h has a twin t (lr_table_twin) that holds versions
   too, among the versions of both, in the record's order */
static int lr_version_number(const LoadRecord *r, const LrHist *h, const LrHist *t, const LrDef *v, int own) {
  if (!t) return own;
  int n = 1;
  for (int i = 0; i < h->n; i++) n += lr_is_version(&h->v[i]) && lr_entry_key(r, &h->v[i]) < lr_entry_key(r, v);
  for (int i = 0; i < t->n; i++) n += lr_is_version(&t->v[i]) && lr_entry_key(r, &t->v[i]) < lr_entry_key(r, v);
  return n;
}
/* the versions of history h, numbered from 1 in their cell, onto
   out[n..cap): the new count, -1 past cap. The cell is the history's own,
   or the one it shares with its twin */
static int lr_hist_versions(Compiler *c, const LrHist *h, ElabVersion *out, int n, int cap) {
  LoadRecord *r = c->lrec;
  const LrHist *t = lr_table_twin(c, h);
  if (t && !lr_first_version(t)) t = NULL;
  int cell = h ? (int)((t && t < h ? t : h) - r->hist) : -1;
  for (int j = 0, m = 0; h && j < h->n; j++) {
    if (!lr_is_version(&h->v[j])) continue;
    if (n == cap) return -1;
    out[n++] = (ElabVersion){ &h->v[j], (int)(h - r->hist), cell, lr_version_number(r, h, t, &h->v[j], ++m) };
  }
  return n;
}
int elab_history_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap) {
  LoadRecord *r = c->lrec;
  return r && r->recorded ? lr_hist_versions(c, lr_hist(r, cls, sg != 0, name, 0), out, 0, cap) : -1;
}
int elab_history_holds_scope(Compiler *c, int cls, int sg, const char *name, int scope) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return -1;
  const LrHist *h = lr_hist(r, cls, sg != 0, name, 0);
  for (int j = 0; h && j < h->n; j++)
    if (lr_is_version(&h->v[j]) && h->v[j].scope == scope) return 1;
  return 0;
}
int elab_main_object_one_entry(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded ? lr_hist(r, LR_MAIN, 0, name, 0) : NULL;
  const LrHist *t = lr_table_twin(c, h);
  return h && lr_first_version(h) && t && lr_first_version(t);
}
/* May call id, of history h's name, meet version v (whose def is at pv)
   through the arms before the visibility word at pw runs? Not where it
   runs only before the def, or at a point where the record knows the live
   version (it takes that version, with its visibility there), or first
   after the word (elab_point_from: a call in a method body from its def's
   statement). A call made since the record's map (a dynamic send's arm,
   made in the fixpoint and asked while the plan holds the map) has no
   point yet: it may, and *unmapped says so. */
static int lr_vis_call_ahead(Compiler *c, const LrHist *h, const LrHist *t, const LrDef *v, LoadPoint pv, LoadPoint pw, int id, int *unmapped) {
  if (id >= elab_fresh(c)->n) return *unmapped = 1;
  LoadPoint q = elab_point_of(c, id);
  const LrDef *at = NULL;
  if (q.region >= 0 && ((elab_cmp(q, pv) == PROG_BEFORE && !lr_runs_again(c, v->node, q)) || lr_own(c, h, t, q, 0, 0, &at) == ELAB_YES))
    return 0;
  return elab_cmp(pw, elab_point_from(c, id)) != PROG_BEFORE;
}
/* ...is d a visibility word whose effect only the run decides: it stands under a condition (LrDef.may), and is placed? (module_function's
   copies are the module's class side, which waits for its cells) */
static int lr_word_gated(Compiler *c, const LrDef *d) {
  return d->kind == LR_VIS && !d->unplaced && !d->absent && !d->body && d->may && !lr_word_is_mf(c->nt, d->node);
}
/* ...does word node stand where a write of its visibility cell goes: a statement of a list, or an expression whose own call gives the
   write (vis_decl_call, cplan_vis_cell_after)? par: the parents (elab_node_parents) */
static int lr_word_stmt_cell(Compiler *c, const int *par, int np, int node) {
  int up = node >= 0 && node < np ? par[node] : -1;
  return up >= 0 && (nt_kind(c->nt, up) == NK_StatementsNode || vis_decl_call(c, node));
}
/* The visibility a version's face arm takes (elab_version_vis), for
   version v of history h: its def's, or that of the last visibility word
   that runs on it, where the record proves the word runs, on it, ahead of
   every call of the name that may meet it. A word of h or of its twin t
   (main's and Object's histories of a name are one entry of Object's
   table) runs on v where v is live at its point (lr_own past the words);
   it is proved where it runs once, surely and whole, at its point, and
   every call with a receiver, or send of the name by a literal Symbol,
   that may meet v through the arms first runs after the word
   (lr_vis_call_ahead). A send whose name the record cannot read counts
   as a call of the name where it stands: the calls of each name the
   fixpoint makes for it (desugar_dynamic_send) stand there, and an answer
   kept before they are made has to hold for them.
   Anything else (a word that may run, in a loop, a branch, after a
   statement that may raise; a call that may run between the def and the
   word; a word whose version the record cannot tell) is known only at run
   time (-1): the arm reads the visibility cell its writes keep
   (elab_version_word), where every word of the name in the two histories
   has a write that runs when it does (lr_vis_cellable): a word that is a
   statement of a list has one next to it, and a word inside an expression
   (`c && public(:m)`, `x = (c and public(:m))`, which may not run when the
   statement holding it does) whose own call gives its value
   (vis_decl_call) writes the cell as it runs (cplan_vis_cell_after).
   Where one has none (a word in a method body or a builder's block), the
   def's, as the arms took it before. */
static int lr_vis_cellable(Compiler *c, const LrHist *h, const LrHist *t) {
  int np = 0;
  const int *par = elab_node_parents(c, &np);
  for (int k = 0; k < 2; k++)
    for (int i = 0, n = k ? (t ? t->n : 0) : h->n; i < n; i++) {
      const LrDef *w = k ? &t->v[i] : &h->v[i];
      if (w->kind != LR_VIS) continue;
      if (w->unplaced || (!w->body && elab_point_of(c, w->node).region < 0) || !lr_word_stmt_cell(c, par, np, w->node)) return 0;
    }
  return 1;
}
/* The entry, in Object's history of v's name, of the copy a reopened
   Kernel's def v in main's history has in Object's reopening
   (desugar_kernel_reopen, kernel_copy): the one that carries Kernel's
   visibility, with the reopening's visibility words, where main's entry
   has main's private default. NULL for any other entry. *oh: its history */
static const LrDef *lr_kernel_copy(Compiler *c, const LrHist *h, const LrDef *v, const LrHist **oh) {
  LoadRecord *r = c->lrec;
  int cp = h->a == LR_MAIN ? (int)nt_int(c->nt, v->node, "kernel_copy", 0) - 1 : -1, o = lr_core(r, CORE_OBJECT);
  *oh = cp >= 0 && o >= 0 ? lr_hist(r, o, 0, h->name, 0) : NULL;
  for (int j = 0; *oh && j < (*oh)->n; j++)
    if ((*oh)->v[j].node == cp) return &(*oh)->v[j];
  return NULL;
}
static int lr_version_vis(Compiler *c, const LrHist *h, const LrDef *v, int *unmapped, int physical) {
  const NodeTable *nt = c->nt;
  const LrHist *kh = NULL;
  const LrDef *k = lr_kernel_copy(c, h, v, &kh);
  if (k) return lr_version_vis(c, kh, k, unmapped, physical);   /* (Kernel's method: its copy's visibility) */
  const LrHist *t = lr_table_twin(c, h);
  LoadPoint pv = elab_point_of(c, v->node), pw = { -1, -1, -1 };
  int vis = v->vis, changed = 0;
  if ((pv.region < 0 && !v->body) || v->unplaced) return v->vis;
  for (int k = 0; k < 2; k++)
    for (int i = 0, n = k ? (t ? t->n : 0) : h->n; i < n; i++) {
      const LrDef *w = k ? &t->v[i] : &h->v[i], *at = NULL;
      if (w->kind != LR_VIS) continue;
      LoadPoint p = elab_point_of(c, w->node);
      int o = w->unplaced || w->body || v->body || p.region < 0 ? ELAB_UNKNOWN : lr_own(c, h, t, p, 0, 0, &at);
      if (o == ELAB_NO || o == LR_STOP || (o == ELAB_YES && at != v)) continue;   /* (it runs on another version, or on none) */
      if (o != ELAB_YES || w->may || elab_point_partial(c, w->node)) return lr_vis_cellable(c, h, t) ? -1 : v->vis;
      changed |= w->vis != v->vis;
      if (pw.region < 0 || elab_cmp(pw, p) == PROG_BEFORE) pw = p, vis = w->vis;
    }
  if (!changed) return v->vis;
  if (physical && lr_vis_cellable(c, h, t)) return -1;
  for (int id = an_calls_named_first(c, h->name); id >= 0; id = an_calls_named_next(id))
    if (nt_kind(nt, id) == NK_CallNode && sp_streq(nt_str(nt, id, "name"), h->name) &&
        (nt_ref(nt, id, "receiver") >= 0 || nt_str(nt, id, "vis_enforce")) && lr_vis_call_ahead(c, h, t, v, pv, pw, id, unmapped))
      return lr_vis_cellable(c, h, t) ? -1 : v->vis;
  /* (and a send of the name by a literal Symbol, `x.public_send(:m)`, as
     lr_readers reads one, or of a name the record cannot read) */
  int *sends = NULL, ns = an_calls_named_if(c, is_send_family, nt->count, &sends), ahead = 0;
  for (int k = 0; k < ns && !ahead; k++) {
    const char *by = call_sent_name(nt, sends[k], NULL);
    ahead = (!by || sp_streq(by, h->name)) && lr_vis_call_ahead(c, h, t, v, pv, pw, sends[k], unmapped);
  }
  free(sends);
  return !ahead ? vis : lr_vis_cellable(c, h, t) ? -1 : v->vis;
}
int elab_version_vis(Compiler *c, const ElabVersion *ev) {
  LoadRecord *r = c->lrec;
  LrHist *h = r && r->recorded && ev->hist >= 0 && ev->hist < r->nhist ? &r->hist[ev->hist] : NULL;
  if (!h || ev->v < h->v || ev->v >= h->v + h->n) return ev->v->vis;
  LrDef *v = &h->v[ev->v - h->v];
  if (v->arm_vis) return v->arm_vis - 2;
  /* (an answer that met a call with no point yet is not kept: it is
     asked again once the map places the call) */
  int unmapped = 0, vis = lr_version_vis(c, h, v, &unmapped, 0);
  if (!unmapped) v->arm_vis = (unsigned char)(vis + 2);
  return vis;
}
/* Reflection can observe a visibility word even with no call of the name. */
int elab_physical_version_vis(Compiler *c, const ElabVersion *ev) {
  const LoadRecord *r = c->lrec;
  if (!r || !r->recorded || ev->hist < 0 || ev->hist >= r->nhist) return ev->v->vis;
  int unmapped = 0;
  return lr_version_vis(c, &r->hist[ev->hist], ev->v, &unmapped, 1);
}
/* See analyze.h. */
static int lr_hist_has_partial_vis(Compiler *c, const LrHist *h, const LrHist *t) {
  for (int k = 0; k < 2; k++)
    for (int i = 0, n = k ? (t ? t->n : 0) : h->n; i < n; i++) {
      const LrDef *w = k ? &t->v[i] : &h->v[i];
      if (w->kind == LR_VIS && (w->unplaced || w->absent || elab_point_partial(c, w->node))) return 1;
    }
  return 0;
}
int elab_method_vis_gated(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  LrVers *x = r && r->recorded && name ? lr_vers(r, name) : NULL;
  if (!x) return 0;
  if (!x->vgate) {
    int gated = 0, unm = 0;
    for (int i = x->first; i >= 0 && !gated; i = r->hist[i].nlink) {
      const LrHist *h = &r->hist[i], *t = lr_table_twin(c, h);
      int partial = lr_hist_has_partial_vis(c, h, t);
      for (int j = 0; j < h->n && !gated && !h->b; j++) {
        if (lr_word_gated(c, &h->v[j]) && lr_vis_cellable(c, h, t)) { gated = 1; break; }
        if (!partial && lr_is_version(&h->v[j]) && h->v[j].kind != LR_UNDEF && h->v[j].kind != LR_REMOVE &&
            lr_version_vis(c, h, &h->v[j], &unm, 0) < 0)
          gated = 1;
      }
    }
    if (!unm || gated) x->vgate = (unsigned char)(gated ? 2 : 1);
    return gated;
  }
  return x->vgate == 2;
}

int elab_history_vis_word(Compiler *c, int cls, int sg, const char *name) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded && name ? lr_hist(r, cls, sg != 0, name, 0) : NULL;
  for (int j = 0; h && j < h->n; j++)
    if (h->v[j].kind == LR_VIS && !h->v[j].unplaced && !h->v[j].absent) return 1;
  return 0;
}

static int lr_chain_may_hold(Compiler *c, int cls, int sg, int k, LoadPoint p);
/* See analyze.h. */
int elab_method_vis_tied(Compiler *c, int cls, const char *name, int def_cls, LoadPoint p) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded && name ? lr_vers(r, name) : NULL;
  int tied = 0;
  for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink) {
    const LrHist *h = &r->hist[i];
    if (h->b || (h->a != def_cls && !lr_chain_may_hold(c, cls, 0, h->a, p))) continue;
    int last = 0;   /* (the last word of the history decides: a gate word ties, one under a condition of its own does not) */
    for (int j = 0; j < h->n; j++)
      if (h->v[j].kind == LR_VIS) last = h->v[j].gate ? 1 : h->v[j].may ? 2 : 0;
    if (h->a == def_cls) tied = last == 1;
    else if (last == 2) return 0;   /* (a module's or a superclass's own word under a condition on the lookup: its cell answers) */
  }
  return tied;
}
int elab_version_word(Compiler *c, const ElabVersion *ev, int i, int *node, int *vis, int *elem) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded && ev->hist >= 0 && ev->hist < r->nhist ? &r->hist[ev->hist] : NULL;
  const LrHist *t = lr_table_twin(c, h);
  const LrDef *w = !h || i < 0 ? NULL : i < h->n ? &h->v[i] : t && i - h->n < t->n ? &t->v[i - h->n] : NULL;
  if (!w) return -1;
  if (w->kind != LR_VIS) return 0;
  *node = w->node, *vis = w->vis;
  /* (the element of the word that names it, the first of the elements it is: a word runs the names in order) */
  *elem = -1;
  for (int k = 0, n = elab_word_elems(c->nt, w->node); *elem < 0 && k < n; k++) {
    const char *nm = elab_word_elem(c->nt, w->node, k, NULL);
    if (nm && sp_streq(nm, h->name)) *elem = k;
  }
  return w->gate ? 2 : 1;
}
int elab_kernel_def_vis_at(Compiler *c, int node, const char *name) {
  LoadRecord *r = c->lrec;
  ElabVersion vs[32];
  int n = elab_history_versions(c, LR_MAIN, 0, name, vs, 32), last = -1;
  LoadPoint p = elab_point_of(c, node);
  if (!r || p.region < 0 || !lr_ready(c, p)) return -1;
  for (int i = 0; i < n; i++)
    if (nt_int(c->nt, vs[i].v->node, "kernel_def", 0) && !vs[i].v->unplaced &&
        elab_cmp(elab_point_of(c, vs[i].v->node), p) == PROG_BEFORE)
      last = i;
  int kc = lr_core(r, CORE_KERNEL), bvis = last >= 0 ? (int)nt_int(c->nt, vs[last].v->node, "kernel_vis", 0) : 0;
  if (!bvis) return -1;
  /* (Kernel's words of the name stay where the reopening has them: the last one placed before node, as a call there
     reads it (elab_method_vis_at), where it follows the def; with none, the word the def was made under. -1 where
     the record cannot place a word against node, or one placed after node may run before it again, in a loop) */
  const LrHist *kh = kc >= 0 ? lr_hist(r, kc, 0, name, 0) : NULL;
  /* (a word the record has no point for, or runs at a time the syntax does not tell, a body's, a kept block's: it may
     have run before node or not) */
  for (int i = 0; kh && i < kh->n; i++) {
    const LrDef *k = &kh->v[i];
    if (k->unplaced || k->body || elab_point_of(c, k->node).region < 0 || elab_runs_later(c, k->node) ||
        elab_in_unplaced_block(c, k->node) || elab_in_record_kept_block(c, k->node))
      return -1;
  }
  const LrDef *w = NULL;
  int o = kc >= 0 ? lr_search(c, kc, 0, name, -1, p, 0, 1, &w, 0) : ELAB_NO;
  if (o == ELAB_UNKNOWN || (o == ELAB_YES && !w) || lr_hist_runs_again(c, kh, p, 0)) return -1;
  if (o == ELAB_YES && elab_cmp(elab_point_of(c, w->node), elab_point_of(c, vs[last].v->node)) == PROG_AFTER)
    return elab_method_vis_at(c, kc, name, 0, p);
  return lr_vis(bvis);
}
int elab_main_history_marked(Compiler *c, const char *name, const char *mark) {
  ElabVersion vs[32];
  int n = elab_history_versions(c, LR_MAIN, 0, name, vs, 32);
  /* (-1: more versions than the buffer holds, or no record: unsure, which a
     caller that must not answer past a marked version reads as marked) */
  if (n < 0) return 1;
  for (int i = 0; i < n; i++)
    if (nt_int(c->nt, vs[i].v->node, mark, 0)) return 1;
  return 0;
}
ElabStamp elab_stamp(Compiler *c) {
  const LoadRecord *r = c->lrec;
  ElabStamp s = { c->nt->version, 0, 0, 0, 0 };
  if (r) { s.rec = r->ver; s.nhist = r->nhist; s.ncls = r->ncls; s.recorded = r->recorded; }
  return s;
}
int elab_stamp_same(ElabStamp a, ElabStamp b) {
  return a.nt == b.nt && a.rec == b.rec && a.nhist == b.nhist && a.ncls == b.ncls && a.recorded == b.recorded;
}
int elab_chain_versions(Compiler *c, int cls, int sg, const char *name, ElabVersion *out, int cap) {
  LoadRecord *r = c->lrec;
  return r && r->recorded && name && cls >= LR_MAIN ? lr_chain_versions(c, cls, sg, name, out, cap) : -1;
}

/* Can the record answer at p: once it is made, and while the walk records
   it at a point before which every statement is recorded (the frontier)? */
static int lr_ready(Compiler *c, LoadPoint p) {
  const LoadRecord *r = c->lrec;
  return r && (r->recorded || (r->walk && p.region >= 0 && p.seq <= r->frontier));
}

int elab_method_at(Compiler *c, int cls, const char *name, int sg, LoadPoint p, const LrDef **out) {
  if (out) *out = NULL;
  if (!lr_ready(c, p) || !name) return ELAB_UNKNOWN;
  int o = lr_search(c, cls, sg, name, -1, p, p.region < 0, 0, out, 0);
  return o == LR_STOP ? ELAB_NO : o;
}

/* main's singleton class's part of the lookup at p: EMC_MAIN (its prepends and own methods, *out the definition),
   EMC_CORE (the core's methods main has, main_self_method), EMC_EXTEND (an extended module's, *out), EMC_STOP (an undef
   there: no method, and none behind it), EMC_NONE (nothing: the lookup goes on into Object's chain), or -1 where the
   record cannot say (*unsure the grade of what could not be placed: 2 for a mixin that may not have run and holds the
   name, lr_search_one). */
static int lr_main_singleton_step(Compiler *c, const char *name, LoadPoint p, const LrDef **out, int *unsure) {
  int late = p.region < 0;
  *out = NULL;
  /* its prepends, then its own table (LR_SHADOW: not its extends); a mixin's undef stops the lookup, as main's own does */
  int o = lr_search_one(c, LR_MAIN, 1, name, -1, p, late, 0, out, 0, unsure, LR_SHADOW | LR_MIXIN_STOPS);
  if (*unsure || o == ELAB_UNKNOWN) return -1;
  if (o == ELAB_YES) return EMC_MAIN;
  *out = NULL;
  if (o == LR_STOP) return EMC_STOP;
  /* an own table no entry has touched by p holds the core's methods of main's (main_self_method: to_s and inspect, and
     the private include, public, private, define_method, ...), ahead of the extends; a removal took one (or the
     program's def that replaced it) away, and the search goes on past it */
  const LrDef *v = NULL;
  lr_own(c, lr_hist(c->lrec, LR_MAIN, 1, name, 0), NULL, p, late, 0, &v);
  if (!v && main_self_method(name)) return EMC_CORE;
  o = lr_search_one(c, LR_MAIN, 1, name, -1, p, late, 0, out, 0, unsure, LR_MIXIN_STOPS);
  if (*unsure || o == ELAB_UNKNOWN) return -1;
  if (o == ELAB_YES) return EMC_EXTEND;
  *out = NULL;
  return o == LR_STOP ? EMC_STOP : EMC_NONE;
}
int elab_main_singleton_at(Compiler *c, const char *name, LoadPoint p, const LrDef **out) {
  if (out) *out = NULL;
  if (!lr_ready(c, p) || !name) return ELAB_UNKNOWN;
  const LrDef *d = NULL;
  int unsure = 0, st = lr_main_singleton_step(c, name, p, &d, &unsure);
  if (st < 0) return ELAB_UNKNOWN;
  if (st == EMC_STOP) return ELAB_STOP;   /* an undef there (or an extended module's): no method, and none behind it */
  if (st == EMC_NONE)
    /* (a point that may run before and after the removal, late: a method's body, reads the core's where nothing past it
       answers, as live at the load's start) */
    return p.region < 0 && main_self_method(name) ? ELAB_YES : ELAB_NO;
  if (out && (st == EMC_MAIN || st == EMC_EXTEND)) *out = d;
  return ELAB_YES;
}
/* See analyze.h. One ancestor's part, then the step it is: a found
   definition's own class tells an extend's or a mixin's module from main's
   or Object's own entries. */
static int lr_main_chain_one(Compiler *c, int cls, int sg, const char *name, LoadPoint p, unsigned how, const LrDef **out, int *unsure) {
  int late = p.region < 0;
  *out = NULL;
  int o = lr_search_one(c, cls, sg, name, -1, p, late, 0, out, 0, unsure, how | LR_MIXIN_STOPS);
  if (o != ELAB_YES) *out = NULL;
  return o;
}
/* Object's includes with main's top-level ones (an include in a block the load runs at once is main's own), latest
   first in the record's order of the two statements (elab_order, as lr_walk_object): the first that has run and holds
   name answers. Two statements the record cannot order, one holding name, leave it unsure (2). */
static int lr_main_includes(Compiler *c, const char *name, LoadPoint p, int oc, const LrDef **out, int *unsure) {
  LoadRecord *r = c->lrec;
  int late = p.region < 0;
  LrClass *ko = oc >= 0 ? lr_class(r, oc) : NULL, *km = lr_class(r, LR_MAIN);
  *out = NULL;
  for (int i = lr_next_include(ko, ko ? ko->nmix - 1 : -1), j = lr_next_include(km, km ? km->nmix - 1 : -1); i >= 0 || j >= 0;) {
    int ord = i < 0 ? PROG_BEFORE : j < 0 ? PROG_AFTER : elab_order(c, ko->mix[i].node, km->mix[j].node);
    if (ord == PROG_UNKNOWN) {
      int a = lr_search_mix(c, oc, 0, ko, i, name, -1, p, late, 0, out, 0, unsure, LR_MIXIN_STOPS);
      int b = lr_search_mix(c, LR_MAIN, 0, km, j, name, -1, p, late, 0, out, 0, unsure, LR_MIXIN_STOPS);
      if (a != ELAB_NO || b != ELAB_NO) *unsure = 2;   /* (neither holding name: their order changes no answer) */
      i = lr_next_include(ko, i - 1), j = lr_next_include(km, j - 1);
      continue;
    }
    int o = ord == PROG_BEFORE ? lr_search_mix(c, LR_MAIN, 0, km, j, name, -1, p, late, 0, out, 0, unsure, LR_MIXIN_STOPS)
                               : lr_search_mix(c, oc, 0, ko, i, name, -1, p, late, 0, out, 0, unsure, LR_MIXIN_STOPS);
    if (o != ELAB_NO) return o;
    if (ord == PROG_BEFORE) j = lr_next_include(km, j - 1);
    else i = lr_next_include(ko, i - 1);
  }
  *out = NULL;
  return ELAB_NO;
}
int elab_main_chain_at(Compiler *c, const char *name, LoadPoint p, int from_object, const LrDef **out, int *step) {
  LoadRecord *r = c->lrec;
  *out = NULL;
  *step = EMC_NONE;
  if (!lr_ready(c, p) || !name) return ELAB_UNKNOWN;
  int unsure = 0, o;
  const LrDef *d = NULL;
  if (!from_object) {
    /* main's singleton class: its prepends and own methods, the core's own of main's, then its extends */
    int st = lr_main_singleton_step(c, name, p, &d, &unsure);
    if (st < 0) { if (unsure == 2) *step = EMC_UNSURE; return ELAB_UNKNOWN; }
    if (st == EMC_STOP) { *step = EMC_STOP; return ELAB_NO; }
    if (st != EMC_NONE) { *step = st; *out = st == EMC_CORE ? NULL : d; return ELAB_YES; }
  }
  /* Object's prepends, its own entries with main's top-level ones (one table), its includes; then Kernel's
     reopening. A definition of a module's on Object's shadow pass is a prepend's. */
  int oc = lr_core(r, CORE_OBJECT), kc = lr_core(r, CORE_KERNEL);
  if (oc >= 0) {
    o = lr_main_chain_one(c, oc, 0, name, p, LR_SHADOW, &d, &unsure);
    if (unsure || o == ELAB_UNKNOWN) { if (unsure == 2) *step = EMC_UNSURE; return ELAB_UNKNOWN; }
    if (o == LR_STOP) { *step = EMC_STOP; return ELAB_NO; }
    if (o == ELAB_YES) {
      int sc = d && d->scope > 0 && d->scope < c->nscopes ? c->scopes[d->scope].class_id : -1;
      *step = sc >= 0 && sc != comp_core_class(c, CORE_OBJECT) ? EMC_PREPEND : EMC_OWN;
      *out = d;
      return ELAB_YES;
    }
  }
  o = lr_main_chain_one(c, LR_MAIN, 0, name, p, LR_SHADOW, &d, &unsure);
  if (unsure || o == ELAB_UNKNOWN) { if (unsure == 2) *step = EMC_UNSURE; return ELAB_UNKNOWN; }
  if (o == LR_STOP) { *step = EMC_STOP; return ELAB_NO; }
  if (o == ELAB_YES) { *step = EMC_OWN; *out = d; return ELAB_YES; }
  o = lr_main_includes(c, name, p, oc, &d, &unsure);
  if (unsure || o == ELAB_UNKNOWN) { if (unsure == 2) *step = EMC_UNSURE; return ELAB_UNKNOWN; }
  if (o == LR_STOP) { *step = EMC_STOP; return ELAB_NO; }
  if (o == ELAB_YES) { *step = EMC_INCLUDE; *out = d; return ELAB_YES; }
  if (kc >= 0) {
    o = lr_main_chain_one(c, kc, 0, name, p, 0, &d, &unsure);
    if (unsure || o == ELAB_UNKNOWN) { if (unsure == 2) *step = EMC_UNSURE; return ELAB_UNKNOWN; }
    if (o == LR_STOP) { *step = EMC_STOP; return ELAB_NO; }
    if (o == ELAB_YES) { *step = EMC_KERNEL; *out = d; return ELAB_YES; }
  }
  return ELAB_NO;
}
int elab_object_own_version_at(Compiler *c, const char *name, LoadPoint p) {
  LoadRecord *r = c->lrec;
  int oc = r ? lr_core(r, CORE_OBJECT) : -1;
  if (!lr_ready(c, p) || !name || oc < 0) return ELAB_UNKNOWN;
  int o = lr_own(c, lr_hist(r, oc, 0, name, 0), NULL, p, p.region < 0, 0, NULL);
  return o == LR_STOP ? ELAB_NO : o;
}
/* May version v not have run by p: it sits under a condition (a branch, a rescue, a modifier; or the dispatcher a lone
   one is lowered to) or in an iterator's body, and p does not come after it in the branch or body that holds it
   (lr_may_dominates: that run has made it), or is a file's whose require may not run where it stands
   (sp_req_always_runs)? */
static int lr_may_not_have_run(Compiler *c, const LrDef *v, LoadPoint p) {
  if (!v) return 0;
  elab_fresh(c);
  LrStmt f;
  const LrStmt *st = lr_form_stmt(c, v->node, &f);
  /* a def a file defines is made where the file's require runs: the file's root carries whether that require may not
     run where it stands (prog_load_deferred), the one stamp for a file at any depth below such a require */
  if (st && prog_load_deferred(c, st->file)) return 1;
  return nt_int(c->nt, v->node, "cond_lone_disp", 0) ||
         ((v->may || (st && (st->may || st->fmay || st->fpartial))) && !lr_may_dominates(c->lrec, v, p));
}
int elab_own_method_at(Compiler *c, int cls, const char *name, LoadPoint p) {
  if (!lr_ready(c, p) || !name) return ELAB_UNKNOWN;
  const LrDef *v = NULL;
  int unsure = 0, o = lr_search_one(c, cls, 0, name, -1, p, p.region < 0, 0, &v, 0, &unsure, LR_SHADOW);
  /* a definition under a condition (a branch, a rescue, a modifier; or the
     dispatcher a lone one is lowered to) or in an iterator's body may not
     have run, unless p comes after it in the branch or body that holds it
     (lr_may_dominates: that run has made it) */
  if (o == ELAB_YES && lr_may_not_have_run(c, v, p)) return ELAB_UNKNOWN;
  return unsure ? ELAB_UNKNOWN : o == LR_STOP ? ELAB_YES : o;
}
int elab_method_made_at(Compiler *c, int cls, const char *name, LoadPoint p) {
  const LrDef *v = NULL;
  int o = elab_method_at(c, cls, name, 0, p, &v);
  return o == ELAB_YES && lr_may_not_have_run(c, v, p) ? ELAB_UNKNOWN : o;
}

int elab_reached_method_at(Compiler *c, int cls, const char *name, LoadPoint p) {
  if (!lr_ready(c, p) || !name) return ELAB_UNKNOWN;
  int unsure = 0, o = lr_search_one(c, cls, 0, name, -1, p, p.region < 0, 1, NULL, 0, &unsure, 0);
  return unsure ? ELAB_UNKNOWN : o == LR_STOP ? ELAB_YES : o;
}

/* Is the version recorded at node in cls's history of `name` on its
   singleton (an alias in a `class << self`), not on its instance side? */
int elab_version_on_singleton(Compiler *c, int cls, const char *name, int node) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded ? lr_hist(r, cls, 1, name, 0) : NULL;
  for (int i = 0; h && i < h->n; i++)
    if (h->v[i].node == node) return 1;
  return 0;
}

/* Where the version recorded at node in cls's history of `name` (its
   singleton's when sg) stops being that history's live entry: the next
   version's point. */
static int elab_version_end(Compiler *c, int cls, const char *name, int sg, int node, LoadPoint *end) {
  *end = (LoadPoint){ -1, -1, -1 };
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded ? lr_hist(r, cls, sg, name, 0) : NULL;
  int i = 0;
  while (h && i < h->n && !(h->v[i].node == node && lr_is_version(&h->v[i]))) i++;
  LoadPoint p = elab_point_of(c, node);
  if (!h || i == h->n || p.region < 0) return ELAB_UNKNOWN;
  /* a version in another region runs at a time the record does not know: it
     may fall inside the interval, and the history lists it after region 0 */
  for (int j = 0; j < h->n; j++)
    if (j != i && lr_is_version(&h->v[j]) && elab_point_of(c, h->v[j].node).region != p.region) return ELAB_UNKNOWN;
  for (int j = i + 1; j < h->n; j++) {
    const LrDef *v = &h->v[j];
    if (!lr_is_version(v)) continue;
    LoadPoint q = elab_point_of(c, v->node);
    if (v->may || elab_cmp(p, q) != PROG_BEFORE) return ELAB_UNKNOWN;
    *end = q;
    return ELAB_YES;
  }
  return ELAB_NO;
}

/* Is k cls or a superclass of it? */
static int lr_under(Compiler *c, int cls, int k) {
  for (int a = cls, d = 0; a >= LR_MAIN && d < lr_chain_bound(c); a = lr_super(c, a), d++)
    if (a == k) return 1;
  return 0;
}

/* lr_in_ancestry's answer where no point decides it: 1 or 0 for cls or a
   superclass of it (under, lr_under's answer), a class and main; -1 for a
   module, which the search at the point finds or not */
static int lr_in_ancestry_fixed(Compiler *c, int cls, int sg, int k, int under) {
  int tail[LR_TAIL_N];
  if (under) return 1;
  if (k >= 0 && k < c->nclasses && !comp_class_is_module(c, &c->classes[k])) {
    if ((k == comp_core_class(c, CORE_OBJECT) || k == comp_core_class(c, CORE_BASIC_OBJECT)) &&
        (sg || cls < 0 || !comp_class_is_module(c, &c->classes[cls]))) return 1;
    for (int i = sg ? lr_sg_tail_of(c, cls, tail) : 5; i < 5; i++) if (tail[i] == k) return 1;
    return 0;
  }
  return k >= 0 ? -1 : 0;
}
/* Is class or module k one of cls's ancestors (its singleton's when sg)
   at p, or may it be: cls, a superclass, a module mixed into one of them?
   Only a superclass puts a class on a chain, whatever is mixed in, so the
   answer for a class is exact: cls or a superclass of it; Object and
   BasicObject, which end every class's chain whatever its superclass walk
   says (lr_super ends at main), and a module's singleton's; and on a
   singleton's chain the classes lr_sg_tail ends it in. */
static int lr_in_ancestry(Compiler *c, int cls, int sg, int k, LoadPoint p) {
  int o = lr_in_ancestry_fixed(c, cls, sg, k, lr_under(c, cls, k));
  return o >= 0 ? o : lr_search(c, cls, sg, NULL, k, p, 0, 0, NULL, 0) != ELAB_NO;
}

/* Does node's statement run strictly between p0 and p1, or is it not
   known not to (one after p1 that a body around p0 runs again)? */
static int lr_inside(Compiler *c, int node, LoadPoint p0, LoadPoint p1) {
  LoadPoint q = elab_point_of(c, node);
  int a = elab_cmp(p0, q), b = elab_cmp(q, p1);
  return a == PROG_UNKNOWN || b == PROG_UNKNOWN || (a == PROG_BEFORE && b == PROG_BEFORE) ||
         (b == PROG_AFTER && lr_runs_again(c, node, p0));
}

/* The classes that carry a mixin or code the record cannot follow, in order:
   of the others a chain takes nothing (lr_chain_moves, elab_chain_settled,
   through lr_chain_reach). Kept for the histories as they stand. */
static const int *lr_mixed(Compiler *c, int *n) {
  LoadRecord *r = c->lrec;
  if (!r->mixed || r->mixed_of.nhist != r->nhist || r->mixed_of.ncls != r->ncls || r->mixed_of.recorded != r->recorded || r->mixed_of.ver != r->ver) {
    free(r->mixed);
    r->mixed = sp_xmalloc(sizeof(int) * ((size_t)r->ncls + 1));
    r->nmixed = 0;
    for (int k = LR_MAIN; k + 1 < r->ncls; k++) {
      const LrClass *kc = lr_class(r, k);
      if ((kc && kc->nmix) || lr_hist(r, LR_KEY_OPAQUE, lr_const_owner(k), "", 0)) r->mixed[r->nmixed++] = k;
    }
    r->mixed_of.nhist = r->nhist; r->mixed_of.ncls = r->ncls; r->mixed_of.recorded = r->recorded; r->mixed_of.ver = r->ver;
  }
  *n = r->nmixed;
  return r->mixed;
}

/* lr_chain_reach's walk: each class it reaches is marked; it ends (1) at a
   class the record does not hold, and lr_walk's mixin and unsure steps end
   it: a module the record cannot name, or one that may already be among the
   ancestors. A module whose chain it has walked from as deep a start leaves
   out (lr_anc_enter): walked again from there, it would reach the same
   classes, end where it ended, and pass lr_chain_bound only where the deeper
   walk did; from a deeper start it is walked again. So a module reached
   along many paths (modules that include each other's includers) is walked
   once per depth it is reached at, not once per path, and a cycle, whose
   every lap starts deeper, still walks until the bound ends it. */
typedef struct { Compiler *c; struct LrAnc *a; LoadRecord *r; } LrAncWalk;
static int lr_anc_own(void *ud, int cls, int sg) {
  LrAncWalk *x = ud;
  (void)sg;
  if (!lr_class(x->r, cls)) return 1;
  x->a->seen[cls + 1] = x->a->mark;
  return 0;
}
static int lr_anc_stop(void *ud, int cls, int ref) {
  (void)ud; (void)cls; (void)ref;
  return 1;
}
static int lr_anc_mixin(void *ud, int cls, int ref) {
  LrAncWalk *x = ud;
  (void)cls;
  /* an unreopened builtin module has no recorded class or program mixins */
  return lr_is_unreopened_builtin_mod_ref(x->c, ref) ? 0 : 1;
}
static int lr_anc_enter(void *ud, int mod, int depth) {
  LrAncWalk *x = ud;
  if (mod + 1 >= x->r->ncls) return 0;   /* (the walk ends at it: no record class) */
  if (x->a->walked[mod + 1] == x->a->mark && x->a->depth[mod + 1] >= depth) return 1;
  x->a->walked[mod + 1] = x->a->mark;
  x->a->depth[mod + 1] = depth;
  return 0;
}
/* lr_chain_reach's answer for cls's chain (its singleton's when sg), as
   LrAnc.at keeps it */
static int lr_chain_reach_make(Compiler *c, int cls, int sg, const int *mk, int nk) {
  LoadRecord *r = c->lrec;
  struct LrAnc *a = &r->anc;
  LrAncWalk x = { c, a, r };
  LrWalker w = { lr_anc_own, lr_anc_mixin, NULL, NULL, NULL, lr_anc_stop, lr_sg_tail_end(NULL), lr_anc_enter };
  const LrClass *km = lr_class(r, LR_MAIN);
  int tail[LR_TAIL_N], last = cls, sup;
  /* (the tail's Object step takes main's includes, not a prepend of main's,
     which lr_search takes as main's own step) */
  for (int i = 0; sg && km && i < km->nmix; i++)
    if (km->mix[i].kind == LR_PREPEND) return 1;
  /* (lr_walk starts a singleton's tail where the last class of its
     superclass steps starts it, lr_in_ancestry where cls does: they part
     where a chain ends at a module) */
  for (int d = 0; sg && d < lr_chain_bound(c) && (sup = lr_super(c, last)) > LR_MAIN; d++) last = sup;
  if (sg && lr_sg_tail_of(c, last, tail) != lr_sg_tail_of(c, cls, tail)) return 1;
  a->mark++;
  if (lr_walk(c, &w, &x, cls, sg, 0)) return 1;
  if (sg || cls < 0 || cls >= c->nclasses || !comp_class_is_module(c, &c->classes[cls]))
    for (int i = 0, k; i < 2; i++)
      if ((k = comp_core_class(c, i ? CORE_BASIC_OBJECT : CORE_OBJECT)) >= 0) lr_anc_own(&x, k, 0);
  /* lr_under's walk, once for the chain instead of once per class on it:
     the classes the record holds that it meets are cls and its superclasses
     (the classes listed are ones the record holds) */
  for (int u = cls, d = 0; u >= LR_MAIN && d < lr_chain_bound(c); u = lr_super(c, u), d++)
    if (lr_class(r, u)) a->up[u + 1] = a->mark;
  int at = a->nlist;
  a->list = lr_grow(a->list, &a->clist, a->nlist, sizeof *a->list);
  a->list[a->nlist++] = (struct LrAncK){ 0, 0, 0 };
  for (int k = LR_MAIN, i = 0; k + 1 < r->ncls; k++) {   /* (lr_mixed's classes are in class order) */
    while (i < nk && mk[i] < k) i++;
    if (a->seen[k + 1] != a->mark) continue;
    a->list = lr_grow(a->list, &a->clist, a->nlist, sizeof *a->list);
    a->list[a->nlist++] = (struct LrAncK){ k, lr_in_ancestry_fixed(c, cls, sg, k, a->up[k + 1] == a->mark), i < nk && mk[i] == k };
    a->list[at].k++;
  }
  return 2 + at;
}
/* The classes that may be on cls's chain (its singleton's when sg) at any
   point, in class order, each marked whether lr_mixed has it: lr_in_ancestry
   answers no for each class left out, so a loop over the classes (or
   lr_mixed's) that skips a class lr_in_ancestry answers no for loops over
   these (marked) instead. They are the classes lr_walk reaches from cls, at
   no point in particular: each step lr_search takes looking for a module at
   some p is one of lr_walk's (the same order and depths, less the mixins not
   run by p), and lr_walk stops where lr_search answers unknown for any
   module (a class the record does not hold, a module it cannot name, one
   that may already be among the ancestors, a chain longer than it can be);
   with Object and BasicObject, which lr_in_ancestry puts on a class's and a
   singleton's chain. Where the walk stops, on a singleton's chain where main
   has a prepend (which the tail's Object step does not take), and on one
   whose tail the walk would start elsewhere than lr_in_ancestry does, every
   class. Asked once per class side while the record's mixins, superclasses
   and classes hold (hgen, the class shapes, the counts, lr_mixed's own
   state), and only from lr_mixin_dups_settle on: before it lr_walk's
   duplicate asks would keep answers the record drops. One chain's mixed
   classes are few, where a program's are as many as its classes: so a
   question each call asks of each class it may be on (elab_chain_settled,
   lr_span) is not one over every class. NULL for every class. Each class of
   the chain's comes with lr_in_ancestry's answer where no point decides it
   (lr_in_ancestry_fixed: of a class, or of cls or a superclass of it), so
   the question asks only a module's search at the point (lr_chain_on): on a
   chain as deep as the program, with a class mixing in on each step, a
   superclass walk per class asked made each ask quadratic in the chain. */
static const struct LrAncK *lr_chain_reach(Compiler *c, int cls, int sg, int *n) {
  LoadRecord *r = c->lrec;
  struct LrAnc *a = &r->anc;
  int nk;
  const int *mk = lr_mixed(c, &nk);
  if (!a->ready || cls < LR_MAIN || cls + 1 >= r->ncls) return NULL;
  if (!a->at || a->of.hgen != r->hgen || a->of.shape != comp_class_shape_gen() || a->of.ver != r->ver || a->of.nhist != r->nhist ||
      a->of.ncls != r->ncls || a->of.nclasses != c->nclasses || a->of.recorded != r->recorded) {
    free(a->at); free(a->seen); free(a->walked); free(a->depth); free(a->up);
    a->at = sp_xcalloc(2 * (size_t)r->ncls, sizeof(int));
    a->seen = sp_xcalloc((size_t)r->ncls, sizeof(int));
    a->walked = sp_xcalloc((size_t)r->ncls, sizeof(int));
    a->depth = sp_xcalloc((size_t)r->ncls, sizeof(int));
    a->up = sp_xcalloc((size_t)r->ncls, sizeof(int));
    a->nlist = 0; a->mark = 0;
    a->of.hgen = r->hgen; a->of.shape = comp_class_shape_gen(); a->of.ver = r->ver; a->of.nhist = r->nhist;
    a->of.ncls = r->ncls; a->of.nclasses = c->nclasses; a->of.recorded = r->recorded;
  }
  int key = 2 * (cls + 1) + (sg != 0);
  if (!a->at[key]) a->at[key] = lr_chain_reach_make(c, cls, sg != 0, mk, nk);
  if (a->at[key] == 1) return NULL;
  *n = a->list[a->at[key] - 2].k;
  return &a->list[a->at[key] - 1];
}
/* Is class k one of cls's ancestors (its singleton's when sg) at p:
   lr_in_ancestry's answer, from the part e keeps of it where k is one of
   lr_chain_reach's (e, NULL for none) */
static int lr_chain_on(Compiler *c, int cls, int sg, const struct LrAncK *e, int k, LoadPoint p) {
  if (!e) return lr_in_ancestry(c, cls, sg, k, p);
  return e->on >= 0 ? e->on : lr_search(c, cls, sg, NULL, k, p, 0, 0, NULL, 0) != ELAB_NO;
}

/* Does cls's own history of `name` (its singleton's when sg) hold a method
   from before p on: a def at a point that runs for sure, ahead of p, in a
   history nothing removes or undefines one from (a module function's
   copy is such a def of the singleton's)? A mixin behind cls's own
   methods (any but a prepend on that side of cls itself) then changes
   nothing a call on cls finds by the name. */
static int lr_own_holds_from(Compiler *c, int cls, int sg, const char *name, LoadPoint p) {
  ElabVersion vs[16];
  int n = cls >= 0 ? elab_history_versions(c, cls, sg, name, vs, 16) : -1, held = 0;
  for (int i = 0; i < n; i++) {
    if (vs[i].v->kind == LR_REMOVE || vs[i].v->kind == LR_UNDEF) return 0;
    if ((vs[i].v->kind != LR_DEF && vs[i].v->kind != LR_COPY) || elab_point_may(c, vs[i].v->node)) continue;
    LoadPoint q = elab_point_of(c, vs[i].v->node);
    if (q.region >= 0 && elab_cmp(q, p) == PROG_BEFORE) held = 1;
  }
  return held;
}
static int lr_mix_behind_own(int held, int k, int cls, int sg, const LrMixin *m) {
  return held && !(k == cls && m->kind == (sg ? LR_SG_PREPEND : LR_PREPEND));
}
/* Does cls's chain (its singleton's when sg) change for `name` strictly
   between p0 and p1: a module that has or may have the name mixed into a
   class on it, code the record cannot follow run on one of them that may
   define (LR_OPAQUE_DEFINES)? */
static int lr_chain_moves(Compiler *c, int cls, int sg, const char *name, LoadPoint p0, LoadPoint p1) {
  LoadRecord *r = c->lrec;
  int nk = 0, nc = 0;
  const int *mk = lr_mixed(c, &nk);
  const struct LrAncK *ch = lr_chain_reach(c, cls, sg, &nc);
  int held = lr_own_holds_from(c, cls, sg, name, p0);
  for (int i = 0; i < (ch ? nc : nk); i++) {
    if (ch && !ch[i].mixed) continue;
    int k = ch ? ch[i].k : mk[i];
    const LrClass *kc = lr_class(r, k);
    const LrHist *op = lr_hist(r, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
    if (!lr_chain_on(c, cls, sg, ch ? &ch[i] : NULL, k, p1)) continue;
    for (int j = 0; kc && j < kc->nmix; j++) {
      LrMixin *m = &kc->mix[j];
      if (lr_mix_behind_own(held, k, cls, sg, m)) continue;
      if (lr_inside(c, m->node, p0, p1) &&
          (lr_mixin_class(c, m) < 0 || lr_search(c, m->mod, 0, name, -1, p1, 1, 0, NULL, 0) != ELAB_NO)) return 1;
    }
    for (int j = 0; op && j < op->n; j++)
      if (op->v[j].vis == LR_OPAQUE_DEFINES && lr_inside(c, op->v[j].node, p0, p1)) return 1;
  }
  return 0;
}

static void lr_run_points(Compiler *c);
int elab_chain_settled(Compiler *c, int cls, int sg, const char *name, LoadPoint p) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded || !name || cls < LR_MAIN || p.region < 0) return 0;
  lr_run_points(c);
  LoadPoint end = { p.region, r->rend[p.region] };
  int nk = 0, nc = 0;
  const int *mk = lr_mixed(c, &nk);
  const struct LrAncK *ch = lr_chain_reach(c, cls, sg, &nc);
  int held = lr_own_holds_from(c, cls, sg, name, p);
  for (int i = 0; i < (ch ? nc : nk); i++) {
    if (ch && !ch[i].mixed) continue;
    int k = ch ? ch[i].k : mk[i];
    const LrClass *kc = lr_class(r, k);
    if (!lr_chain_on(c, cls, sg, ch ? &ch[i] : NULL, k, end)) continue;
    if (lr_opaque_defines_name(c, k, name)) return 0;
    for (int j = 0; kc && j < kc->nmix; j++) {
      LrMixin *m = &kc->mix[j];
      if (lr_mix_behind_own(held, k, cls, sg, m)) continue;
      if (lr_mixin_lacks(c, m, name)) continue;
      if (lr_later(c, &m->mod, m->ref) < 0) return 0;
      if (lr_search(c, m->mod, 0, name, -1, end, 1, 0, NULL, 0) == ELAB_NO) continue;
      if (elab_mixin_may(c, m) || elab_cmp(elab_point_of(c, m->node), p) != PROG_BEFORE) return 0;
    }
  }
  return 1;
}

static int lr_defines(const LoadRecord *r, const char *name);

static int lr_literal_kind(NodeKind k) {
  return lr_literal_class(k) != NULL;
}
/* the builtin class a literal of kind k makes, NULL for no literal */
static const char *lr_literal_class(NodeKind k) {
  switch (k) {
    case NK_IntegerNode: return "Integer";
    case NK_FloatNode: return "Float";
    case NK_StringNode: case NK_InterpolatedStringNode: return "String";
    case NK_SymbolNode: return "Symbol";
    case NK_ArrayNode: return "Array";
    case NK_HashNode: return "Hash";
    case NK_RangeNode: return "Range";
    case NK_NilNode: return "NilClass";
    case NK_TrueNode: return "TrueClass";
    case NK_FalseNode: return "FalseClass";
    default: return NULL;
  }
}

/* Is call id a definition form given literals or the modules it names,
   or a builtin literal's method given literals when no reopening of a
   builtin the program makes holds a method or a mixin
   (lr_reopens_hold_methods), with no block argument: one with nothing of
   the program's to call (a hook the program defines aside)? */
static int lr_literal_args(const NodeTable *nt, const int *av, int ac, int form);
static int lr_call_on_literals(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name"), *hook[2];
  int recv = nt_ref(nt, id, "receiver"), an = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block"), ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  int form = recv < 0 && nm && definition_form_hooks(nm, 0, hook) > 0;
  return nm && (blk < 0 || nt_kind(nt, blk) == NK_BlockNode) && lr_literal_args(nt, av, ac, form) &&
         (form || (recv >= 0 && lr_literal_kind(nt_kind(nt, recv)) && !lr_reopens_hold_methods(c)));
}

/* Are the arguments av[0..ac) literals (or, to a form, defs as in
   `private def m`, and constants)? */
static int lr_literal_args(const NodeTable *nt, const int *av, int ac, int form) {
  for (int i = 0; i < ac; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (!lr_literal_kind(k) && !(form && (k == NK_DefNode || k == NK_ConstantReadNode || k == NK_ConstantPathNode))) return 0;
  }
  return 1;
}


/* Does node run code of the program's where its statement runs (LR_RUN):
   a call, super or yield of a name the program defines a method by (sent
   by a literal name too); a `new`, `allocate` or raise, which makes an
   object (and runs its initialize); a definition form, def, alias, class
   header or constant write whose hook the program defines; a mixin into an object
   the program holds; code, or a method made or called, by a name the
   record cannot read; a callable made to run later (a lambda, a kept
   block, a method object, a block argument). A require, or the read of a
   constant an autoload is registered for, runs the code of the file it loads
   (a file of another region: lr_region_runs adds what that region runs).
   Or may it (LR_DISPATCH): any other call, and any node but those that
   only hold, read or write values, may run a method of the program's the
   runtime calls by itself (method_name_implicitly_invoked) on an object it
   meets, a callable, or one made by a name the record cannot read. */
enum { LR_RUN = 1, LR_DISPATCH = 2 };

/* The modules whose instance methods an object that is a class (bit 1) or a
   module (bit 2) can have: one extended onto a class or a module, or included
   into Object, Module, Class or Kernel (bit 1), or into a module that has the
   bits. Per class and module, once for the histories as they stand; *all when
   a mixin names a module the record cannot resolve. */
static const unsigned char *lr_class_object_modules(Compiler *c, int *all) {
  LoadRecord *r = c->lrec;
  if (!r->clsmod || r->clsmod_of.nhist != r->nhist || r->clsmod_of.ncls != r->ncls || r->clsmod_of.recorded != r->recorded || r->clsmod_of.ver != r->ver) {
    free(r->clsmod);
    r->clsmod = sp_xcalloc((size_t)r->ncls + 2, 1);
    r->clsmod_all = 0;
    const char *chain = core_class_ancestors("Class");
    for (int again = 1; again;) {
      again = 0;
      for (int k = LR_MAIN; k + 1 < r->ncls; k++) {
        const LrClass *kc = lr_class(r, k);
        int in_chain = k == LR_MAIN || (k >= 0 && core_ancestry_contains(chain, c->classes[k].name));
        unsigned char have = r->clsmod[k + 1] | (in_chain ? 1 : 0);
        for (int j = 0; kc && j < kc->nmix; j++) {
          int m = lr_mixin_class(c, &kc->mix[j]);
          if (m < 0) {   /* a builtin module has no method of the program's unless the program reopens it, which its history says */
            int builtin = 0;
            for (int i = 0; !builtin && builtin_class_at(i); i++) builtin = builtin_class_at(i)->id == m;
            r->clsmod_all |= !builtin;
            continue;
          }
          /* an extend gives the object its target is: a module's or a class's (main's is no class) */
          unsigned char bits = elab_mix_on_singleton(kc->mix[j].kind) ? (k < 0 ? 0 : comp_class_is_module(c, &c->classes[k]) ? 2 : 1) : have;
          if (bits & ~r->clsmod[m + 1]) { r->clsmod[m + 1] |= bits; again = 1; }
        }
      }
    }
    r->clsmod_of.nhist = r->nhist; r->clsmod_of.ncls = r->ncls; r->clsmod_of.recorded = r->recorded; r->clsmod_of.ver = r->ver;
  }
  *all = r->clsmod_all;
  return r->clsmod;
}
/* Can a method of this name be one a class object answers: some history of
   it is a singleton method, a method of Object, Module, Class or Kernel, or a
   method of a module a class object (class_only: not a module's) has
   (lr_class_object_modules)? A name the program defines by no history the
   record holds can. */
static int lr_class_hook(Compiler *c, const char *name, int class_only) {
  LoadRecord *r = c->lrec;
  if (!lr_defines(r, name)) return 0;
  const LrVers *x = lr_vers(r, name);
  if (!x || x->first < 0) return 1;
  int all = 0;
  const unsigned char *mods = lr_class_object_modules(c, &all);
  const char *chain = core_class_ancestors("Class");
  for (int i = x->first; i >= 0; i = r->hist[i].nlink) {
    const LrHist *h = &r->hist[i];
    if (h->a < LR_MAIN || h->b || h->a == LR_MAIN || h->a >= c->nclasses) return 1;
    if (core_ancestry_contains(chain, c->classes[h->a].name) || (comp_class_is_module(c, &c->classes[h->a]) && (all || (mods[h->a + 1] & (class_only ? 1 : 3))))) return 1;
  }
  return 0;
}
/* Does the class header node id fire a hook the program defines: a name the
   syntax table says a header calls on a class (nt_implied_calls), when some
   method of that name is a class object's? */
static int lr_header_hooks(Compiler *c, int id) {
  NtImplied rows[16];
  int n = nt_implied_calls(c->nt, id, rows, 16);
  for (int i = 0; i < n && i < 16; i++)
    if ((rows[i].side & NTS_CLASS) && lr_class_hook(c, rows[i].name, core_method_vis("Class", rows[i].name, 0, NULL) >= 0)) return 1;   /* (a hook Class itself has is a class's) */
  return n > 16;
}

/* The loads of lr_region_runs: edge lists the regions other than 0 that
   the loading nodes read (a node's own run from its estart), 0 for any
   region (an open set); au, the autoload registrations by name */
typedef struct {
  Compiler *c;
  const AutoloadRegistration **au;
  int nau, *edge, nedge, cedge;
} LrLoads;

static int lr_au_cmp(const void *a, const void *b) {
  return strcmp((*(const AutoloadRegistration *const *)a)->name, (*(const AutoloadRegistration *const *)b)->name);
}

/* Add the region of file f to the edges: none for a file of region 0, which the walk places */
static void lr_load_file(LrLoads *t, int f) {
  const NodeTable *nt = t->c->nt;
  const LoadRecord *r = t->c->lrec;
  int root = f > 0 && f < nt_nroots(nt) ? nt_root(nt, f) : -1;
  int g = root >= 0 && root < r->n && r->at[root] >= 0 ? r->st[r->at[root]].region : 0;
  if (g <= 0) return;
  t->edge = lr_grow(t->edge, &t->cedge, t->nedge, sizeof *t->edge);
  t->edge[t->nedge++] = g;
}

/* Add the regions of the files that node id may load: a require's target, a
   computed path's candidates, any for an open set; for a constant read, those
   of the autoloads registered under its name. (The registration's owner is
   not asked: a read's owner is a lookup that reads the run points this pass
   makes, and a name is a superset of it.) */
static void lr_load_regions(LrLoads *t, int id) {
  const NodeTable *nt = t->c->nt;
  if (nt_kind(nt, id) != NK_LoadNode) {
    const char *nm = lr_written_name(nt, id);
    int lo = 0, hi = t->nau;
    while (nm && lo < hi) { int mid = lo + (hi - lo) / 2; if (strcmp(t->au[mid]->name, nm) < 0) lo = mid + 1; else hi = mid; }
    for (; nm && lo < t->nau && sp_streq(t->au[lo]->name, nm); lo++) lr_load_file(t, t->au[lo]->file);
  }
  else if (prog_load_open(nt, id)) {
    t->edge = lr_grow(t->edge, &t->cedge, t->nedge, sizeof *t->edge);
    t->edge[t->nedge++] = 0;
  }
  else
    for (int k = -1, nc = prog_load_ncand(nt, id); k < nc; k++)
      lr_load_file(t, k < 0 ? (int)nt_int(nt, id, "target_file", -1) : prog_load_cand(nt, id, k));
}

static int lr_node_runs(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const LoadRecord *r = c->lrec;
  const int *par = comp_parent_map(c);
  const char *nm = NULL, *sent = NULL, *hook[2];
  int recv, an, ac = 0, hooks = r->defs_computed ? LR_DISPATCH : 0;
  const int *av;
  switch (nt_kind(nt, id)) {
    case NK_CallNode:
      nm = nt_str(nt, id, "name");
      sent = call_sent_name(nt, id, NULL);
      recv = nt_ref(nt, id, "receiver");
      an = nt_ref(nt, id, "arguments");
      av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
      if (!nm || is_new_name(nm) || is_allocate_name(nm) || is_raise_alias(nm) || lr_defines(r, nm) || is_method_object_maker(nm) ||
          (is_mixin_call(nm) && recv >= 0 && nt_kind(nt, recv) != NK_SelfNode && nt_kind(nt, recv) != NK_ConstantReadNode) ||
          (ac && (is_code_eval_name(nm) || (is_method_naming_call(nm) && !vis_arg_name(nt, av[0])) ||
                  (is_send_family(nm) && (!sent || lr_defines(r, sent)))))) return LR_RUN;
      for (int sg = 0; sg < 2; sg++)
        for (int i = definition_form_hooks(nm, sg, hook) - 1; i >= 0; i--)
          if (lr_defines(r, hook[i])) return LR_RUN;
      return lr_call_on_literals(c, id) ? 0 : LR_DISPATCH;
    case NK_AssocNode: recv = nt_ref(nt, id, "key"); return recv >= 0 && lr_literal_kind(nt_kind(nt, recv)) ? 0 : LR_DISPATCH;
    case NK_SuperNode: case NK_ForwardingSuperNode: case NK_YieldNode: case NK_LambdaNode: case NK_BlockArgumentNode: return LR_RUN;
    case NK_BlockNode:
      nm = par[id] >= 0 && nt_kind(nt, par[id]) == NK_CallNode ? nt_str(nt, par[id], "name") : NULL;
      return par[id] >= 0 && elab_block_when(c, par[id], 0) == ELAB_BLK_LATER && !(nm && is_method_naming_call(nm)) ? LR_RUN : 0;
    case NK_DefNode: case NK_AliasMethodNode: return lr_defines(r, "method_added") || lr_defines(r, "singleton_method_added") ? LR_RUN : hooks;
    case NK_ClassNode: return lr_header_hooks(c, id) ? LR_RUN : hooks;
    case NK_ConstantWriteNode: case NK_ConstantPathWriteNode: return lr_defines(r, "const_added") ? LR_RUN : hooks;
    case NK_ProgramNode: case NK_StatementsNode: case NK_ModuleNode: case NK_SingletonClassNode:
    case NK_ConstantReadNode: case NK_ConstantPathNode: case NK_SelfNode: case NK_NilNode: case NK_TrueNode:
    case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
    case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_ParenthesesNode: case NK_BeginNode: case NK_IfNode: case NK_UnlessNode:
    case NK_ElseNode: case NK_WhileNode: case NK_UntilNode: case NK_AndNode: case NK_OrNode:
    case NK_ArgumentsNode: case NK_BlockParametersNode: case NK_ParametersNode: case NK_RequiredParameterNode:
    case NK_LocalVariableReadNode: case NK_LocalVariableWriteNode: case NK_InstanceVariableReadNode:
    case NK_InstanceVariableWriteNode: case NK_GlobalVariableReadNode: case NK_GlobalVariableWriteNode:
    case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode:
      return 0;
    default: return LR_DISPATCH;
  }
}

/* The load-order rapid type analysis (lr_rta): from which statement on an
   instance of each class may exist, and each method body may run.
   Statement by statement it scans the code that statement runs: its own
   nodes, the blocks and lambdas it makes (live where made), and the body
   of each method it may reach, once, when first reached. A call reaches
   the methods of its name: on a constant the record resolves, those of its
   singleton chain; on any receiver, the instance methods of each class an
   instance of which may exist so far (E), and on one not resolved, every
   singleton method too. A node that may call into the runtime
   (lr_node_runs' LR_DISPATCH) calls the names it may call back
   (method_name_implicitly_invoked, method_missing) and those CRuby's core
   calls on the objects and class objects it is given
   (ic_core_callback); a definition form its hooks; super its
   method's name; send, a method object, an Enumerator or `&:sym` its name
   (`&:new` making any class); refine the refining module's methods. A computed
   name, eval, bind or an object loader calls every name and makes any
   class; a method defined by a computed name only calls every name. new,
   allocate, a builder's [], exception and raise make the class
   of a constant they are given (of a class method's self, that class and
   its subclasses; of `x.class`, none new; else any; raise's of each value
   position of its argument). Main and the core
   classes have instances from the start. A region no load places runs
   inside the statement of region 0 that loads it, so the walk goes over
   region 0's statements and scans a region's at the first one that may
   load it: a require naming one of its files, a call of every name or of
   a file loader's name (which may load any file); and from the start
   where no keyed require names it (one in any body, even a method never
   called). Each region is scanned once: a require loads once, and what a
   scan finds holds from its statement on.
   rinst[k + 1]: the first statement an object with k among its ancestors
   may exist (LR_NEVER: none); each def's LrExt.from: the first statement a recorded
   def's body may run, 0 for one the record did not record; rentry[k]: the
   first statement region k's load may run (LR_NEVER: none). All three are
   statements of region 0, the one time every region's code shares: a
   statement of another region is not ordered against them. */
enum { LR_CORE = -4, RQ_INST = 1, RQ_CLASS = 2, LR_RG_NAMED = 1, LR_RG_IN = 2 };
/* Does method body `body` first run after point p, and not again before
   it: p comes before the first statement the body may run on (lr_rta's
   LrExt.from), which does not run again before p (lr_runs_again)? Not
   for late == 1 (as of the load phase's end) */
static int lr_body_runs_after(Compiler *c, int body, LoadPoint p, int late) {
  LoadRecord *r = c->lrec;
  int from = lr_def_from(r, body);
  return from >= LR_POST || (late != 1 && p.region >= 0 && p.seq < from && !lr_runs_again(c, r->st[from].node, p));
}
/* The body whose extent version v of history h takes in place of its
   point: a method body's (LrDef.body); for one at a point of a region other
   than region 0, that region's file root, whose extent the requires that
   load the file give (lr_region_time), asked once the walk is over (the run
   points are made of the record); 0 for one at a point of region 0, which
   is ordered by that point, and for one on a class the region makes, or on
   one nested in it (LoadRecord.rmade), which has run before a call of
   another region reaches it */
static int lr_version_extent(Compiler *c, const LrHist *h, const LrDef *v) {
  LoadRecord *r = c->lrec;
  if (v->body || r->ext_building || !r->recorded || r->walk) return v->body;
  if (elab_point_of(c, v->node).region <= 0) return 0;
  lr_run_points(c);
  r = c->lrec;
  LoadPoint q = elab_point_of(c, v->node);   /* (of the map the run points are made of) */
  if (q.region <= 0 || q.seq < 0) return 0;
  for (int a = h ? h->a : LR_MAIN, k = 0; r->rmade && a >= 0 && a < c->nclasses && k < c->nclasses; a = c->classes[a].enclosing_class, k++)
    if (r->rmade[a + 1] == q.region) return 0;
  int f = r->st[q.seq].file, root = f > 0 && f < nt_nroots(c->nt) ? nt_root(c->nt, f) : -1;
  return root > 0 && root < r->cextix && r->extix[root] ? root : 0;
}
/* See analyze.h. */
int elab_version_extent(Compiler *c, const ElabVersion *ev) {
  LoadRecord *r = c->lrec;
  return r && ev->hist >= 0 && ev->hist < r->nhist ? lr_version_extent(c, &r->hist[ev->hist], ev->v) : ev->v->body;
}
/* Does nothing of history h but v (a version a body makes) run after
   statement sure of region 0 and by point p (late as lr_version_order's):
   every other entry at a point of region 0 no later than sure, and one in
   statement sure itself run before the call bind that runs the body
   (lr_run_order), one of v's own body, which runs in the same run as v,
   in the order lr_last_before reads, or one of another body that first
   runs after p (lr_body_runs_after)? Another body's version may run any
   time otherwise, and so does an entry with no point (unplaced, absent) */
static int lr_alone_after(Compiler *c, const LrHist *h, const LrDef *v, int sure, int bind, LoadPoint p, int late) {
  int vb = lr_version_extent(c, h, v);
  for (int i = 0; h && i < h->n; i++) {
    const LrDef *w = &h->v[i];
    int wb = w == v ? vb : lr_version_extent(c, h, w);
    if (w == v || wb == vb || (wb && lr_body_runs_after(c, wb, p, late))) continue;
    if (wb || w->unplaced || w->absent) return 0;
    LoadPoint q = elab_point_of(c, w->node);
    if (q.region != 0 || q.seq < 0 || q.seq > sure) return 0;
    if (q.seq == sure && (bind < 0 || lr_run_order(c, w->node, bind) != PROG_BEFORE)) return 0;
  }
  return 1;
}
/* The order of version v of history h against point p (late == 1: as of
   the load phase's end): a version at a point, its point's; one a method
   body makes (LrDef.body), and one at a point of a region other than
   region 0 against a point of another region or at the load's end (its
   region's extent, lr_version_extent), the span of statements that body
   may run on: after p
   where p comes before the first statement that body may run on (lr_rta's
   LrExt.from) and that statement does not run again before p
   (lr_runs_again), and after every point for a body that never runs;
   before p from the statement after the body has surely run once
   (LrExt.sure) on, where nothing else of h runs after that statement
   (lr_alone_after: a body one placed statement runs once takes that
   statement's point), and in that statement after the call
   that runs it; not known otherwise, since the body may
   run any number of times. h NULL: the first two only. */
static int lr_version_order(Compiler *c, const LrHist *h, const LrDef *v, LoadPoint p, int late) {
  LoadPoint q = v->body ? (LoadPoint){ -1, -1, -1 } : elab_point_of(c, v->node);
  int body = v->body || (q.region > 0 && (late == 1 || p.region != q.region)) ? lr_version_extent(c, h, v) : 0;
  if (!body) return late == 1 ? (q.region == 0 ? PROG_BEFORE : PROG_UNKNOWN) : elab_cmp(q, p);
  LoadRecord *r = c->lrec;
  if (r->ext_building) return PROG_UNKNOWN;   /* (asked by a call's binding while the extents are built: not ordered yet) */
  lr_run_points(c);
  if (lr_body_runs_after(c, body, p, late)) return PROG_AFTER;
  const LrExt *e = body < r->cextix && r->extix[body] ? &r->ext[r->extix[body] - 1] : NULL;
  int sure = e ? e->sure : LR_NEVER;
  /* (at the sure statement itself, a point its one run (LrExt.bind) comes
     before: `p K.setup, K.made`) */
  int at = e && late != 1 && p.region == 0 && p.seq == sure && e->bind >= 0 && p.node >= 0 && lr_run_order(c, e->bind, p.node) == PROG_BEFORE;
  if (h && sure < LR_POST && (late == 1 || (p.region == 0 && p.seq > sure) || at) && lr_alone_after(c, h, v, sure, e ? e->bind : -1, p, late)) return PROG_BEFORE;
  return PROG_UNKNOWN;
}
/* The class a builder's constant write w makes (`P = Struct.new(:x)`,
   block or not): the class the walk made at the write (record_write_class),
   or LR_CORE for one it made none of (a name no C identifier spells: only
   core ancestors); LR_UNKNOWN_CLASS for any other write */
static int lr_rta_builder(Compiler *c, int w) {
  if (nt_kind(c->nt, w) != NK_ConstantWriteNode || class_def_record(c->nt, w) < 0) return LR_UNKNOWN_CLASS;
  int k = elab_header_class(c, w, NULL, NULL);
  return k >= 0 ? k : LR_CORE;
}
typedef struct { const char *name; int cls; } LrRtaName;
typedef struct {
  Compiler *c; LoadRecord *r;
  int s, n, *key, *ustart, *ulist, *stack, nstack, *hnext, *hfirst, *pend, npend, *hq, nhq;
  unsigned char *hreach, *hn, *rq, *sub, *ext, *seen, *rbits;   /* (rbits: by region, LR_RG_*; hn: by history, how many times it was reached, to 255; seen: by def node, then by handler's block + n) */
  int allinst, cb, allcls, any, builders, ncname, allreg;
  LrRtaName *cname;
  int *kid, *kids;   /* the classes by superclass: kids[kid[p + 1] .. kid[p + 2]) are p's (main's at p = LR_MAIN) */
} LrRta;

/* name's index in the program's method names (r->names), -1 for none */
static int lr_name_ix(const LoadRecord *r, const char *nm) {
  char **p = nm ? bsearch(&nm, r->names, (size_t)r->nnames, sizeof *r->names, lr_name_cmp) : NULL;
  return p ? (int)(p - r->names) : -1;
}
static void lr_rta_reach(LrRta *t, int hi);
static void lr_rta_add(LrRta *t, int k);
static void lr_rta_recv(LrRta *t, int a) {   /* an object with a among its ancestors may exist */
  LoadRecord *r = t->r;
  LrClass *kc = lr_class(r, a);
  if (a < LR_MAIN || a >= t->c->nclasses || r->rinst[a + 1] != LR_NEVER) return;
  r->rinst[a + 1] = t->s;
  for (int h = t->hfirst[a + 1]; h >= 0; h = t->hnext[h])
    if (t->allinst || t->rq[lr_name_ix(r, r->hist[h].name)] & RQ_INST) lr_rta_reach(t, h);
  for (int j = 0; kc && j < kc->nmix; j++)
    if (!elab_mix_on_singleton(kc->mix[j].kind)) lr_rta_add(t, lr_later(t->c, &kc->mix[j].mod, kc->mix[j].ref));
}
/* k and its superclasses into E. A class lr_rta_recv has reached got its
   superclasses with it (every way in is through here, a mixin's too), so
   the walk stops at the first one reached: the rest of the chain is in
   already. That is also what ends a chain that loops. */
static void lr_rta_add(LrRta *t, int k) {   /* k into E */
  for (int a = k; a >= LR_MAIN && a < t->c->nclasses && t->r->rinst[a + 1] == LR_NEVER; a = lr_super(t->c, a)) lr_rta_recv(t, a);
}
static void lr_rta_ext(LrRta *t, int m, int d) {   /* module m extended onto a class, or included into one that is */
  LrClass *mc = lr_class(t->r, m);
  if (m < 0 || m >= t->c->nclasses || t->ext[m + 1] || d > 64) return;
  t->ext[m + 1] = 1;
  for (int j = 0; mc && j < mc->nmix; j++)
    if (!elab_mix_on_singleton(mc->mix[j].kind)) lr_rta_ext(t, lr_later(t->c, &mc->mix[j].mod, mc->mix[j].ref), d + 1);
}
/* Region k's load may run from statement t->s on: its statements are
   scanned there (lr_rta_drain), once */
static void lr_rta_enter(LrRta *t, int k) {
  if (k <= 0 || k >= t->r->nregion || (t->rbits[k] & LR_RG_IN)) return;
  t->rbits[k] |= LR_RG_IN;
  t->r->rentry[k] = t->s;
  t->pend[t->npend++] = k;
}
static void lr_rta_enter_all(LrRta *t) {
  for (int k = 1; !t->allreg && k < t->r->nregion; k++) lr_rta_enter(t, k);
  t->allreg = 1;
}
/* The region file f's statements are in, -1 for none */
static int lr_rta_region(const LrRta *t, int f) {
  const NodeTable *nt = t->c->nt;
  int root = f > 0 && f < nt_nroots(nt) ? nt_root(nt, f) : -1;
  return root >= 0 && root < t->n && t->r->at[root] >= 0 ? t->r->st[t->r->at[root]].region : -1;
}
/* The regions require id may load: its file's, those of the set its
   computed path may name, every one for a set of any file; entered
   (enter), or else only marked as named by a require */
static void lr_rta_loads(LrRta *t, int id, int enter) {
  const NodeTable *nt = t->c->nt;
  if (prog_load_open(nt, id)) {
    if (enter) lr_rta_enter_all(t);
    for (int k = 1; !enter && k < t->r->nregion; k++) t->rbits[k] |= LR_RG_NAMED;
    return;
  }
  for (int k = -1, nc = prog_load_ncand(nt, id); k < nc; k++) {
    int g = lr_rta_region(t, k < 0 ? (int)nt_int(nt, id, "target_file", -1) : prog_load_cand(nt, id, k));
    if (g > 0 && enter) lr_rta_enter(t, g);
    else if (g > 0) t->rbits[g] |= LR_RG_NAMED;
  }
}
/* name called on an object of E (RQ_INST) or on any class object (RQ_CLASS);
   a file loader's name (a send of require, its method object, an alias of
   it) may load any file */
static void lr_rta_call(LrRta *t, const char *name, int how) {
  LoadRecord *r = t->r;
  if (!t->allreg && is_file_load_name(name)) lr_rta_enter_all(t);
  int x = lr_name_ix(r, name);
  if (x < 0 || (t->rq[x] & how) == how) return;
  how &= ~t->rq[x];
  t->rq[x] |= (unsigned char)how;
  const LrVers *v = lr_vers(r, name);
  for (int i = v ? v->first : -1; i >= 0; i = r->hist[i].nlink) {
    const LrHist *h = &r->hist[i];
    if (h->a >= LR_MAIN && h->a < t->c->nclasses && (((how & RQ_INST) && !h->b && r->rinst[h->a + 1] != LR_NEVER) ||
                                                     ((how & RQ_CLASS) && (h->b || t->ext[h->a + 1])))) lr_rta_reach(t, i);
  }
}
static void lr_rta_reach_by(LrRta *t, int hi);
/* name called on class k: its singleton chain's, its extended modules'.
   once: by a call that runs when statement t->s does and at no other time
   (lr_rta_once), which reaches only the singleton versions made by then */
static void lr_rta_chain(LrRta *t, const char *name, int k, int once) {
  LoadRecord *r = t->r;
  for (int a = k, d = 0; a >= LR_MAIN && a < t->c->nclasses && d < lr_chain_bound(t->c); a = lr_super(t->c, a), d++) {
    LrClass *kc = lr_class(r, a);
    LrHist *h = lr_hist(r, a, 1, name, 0);
    if (h && once) lr_rta_reach_by(t, (int)(h - r->hist));
    else if (h) lr_rta_reach(t, (int)(h - r->hist));
    for (int j = 0; kc && j < kc->nmix; j++)
      if (elab_mix_on_singleton(kc->mix[j].kind)) lr_rta_call(t, name, RQ_CLASS);   /* the modules extended (lr_rta_ext) */
  }
}
static void lr_rta_call_on(LrRta *t, const char *name, int k, int once) {
  lr_rta_call(t, name, RQ_INST);
  lr_rta_chain(t, name, k, once);
}
static void lr_rta_unit(LrRta *t, int d) {
  if (d < 0 || d >= t->n || t->seen[d]) return;
  t->seen[d] = 1;
  if (d < t->r->cextix && t->r->extix[d] && t->r->ext[t->r->extix[d] - 1].from == LR_NEVER) t->r->ext[t->r->extix[d] - 1].from = t->s;
  t->stack[t->nstack++] = d;
}
/* Exit handler block b, registered by a call or an END scanned, runs once
   the load is over: its nodes are a unit of their own (lr_rta's key), kept
   for the post-load pass, not scanned where it stands */
static void lr_rta_handler(LrRta *t, int b) {
  if (b < 0 || b >= t->n || t->seen[t->n + b]) return;
  t->seen[t->n + b] = 1;
  t->hq[t->nhq++] = b;
}
static void lr_rta_all(LrRta *t, int inst);
/* The instance versions of `name` on module a, and of the originals its
   aliases take, as the copy of a module_function runs them though no object
   of the module may exist to call them */
static void lr_rta_inst(LrRta *t, int a, const char *name, int depth) {
  const LrHist *h = depth < 64 ? lr_hist(t->r, a, 0, name, 0) : NULL;
  if (!h || t->hreach[h - t->r->hist]) return;
  lr_rta_reach(t, (int)(h - t->r->hist));
  for (int j = 0; j < h->n; j++)
    if (h->v[j].kind == LR_ALIAS && h->v[j].target) lr_rta_inst(t, a, h->v[j].target, depth + 1);
}
/* The block of define_method call d (LrExt.dm), its method reached at
   statement t->s: its body may run from there on */
static void lr_rta_dm(LrRta *t, int d) {
  const LoadRecord *r = t->r;
  int b = d >= 0 && d < t->n && nt_kind(t->c->nt, d) == NK_CallNode ? nt_ref(t->c->nt, d, "block") : -1;
  LrExt *e = b >= 0 && b < r->cextix && r->extix[b] ? &r->ext[r->extix[b] - 1] : NULL;
  if (e && e->dm && e->from == LR_NEVER) e->from = t->s;
}
/* A module_function copy (on h, the singleton's history) runs the instance
   method as it stood at the copy: the def of the copy's scope (lr_copy_scopes
   gives a named copy one) or its define_method's block; for a copy of a
   method with none, the instance history of the name */
static void lr_rta_copy(LrRta *t, const LrHist *h, const LrDef *v) {
  if (v->scope > 0) {
    lr_rta_unit(t, t->c->scopes[v->scope].def_node);
    lr_rta_dm(t, t->c->scopes[v->scope].def_node);
  }
  else lr_rta_inst(t, h->a, v->target, 0);
}
static void lr_rta_version(LrRta *t, const LrHist *h, const LrDef *v) {
  if (v->kind == LR_DEF) lr_rta_unit(t, v->node);
  else if (v->kind == LR_DEFINE_METHOD) lr_rta_dm(t, v->node);
  else if ((v->kind == LR_ALIAS || v->kind == LR_COPY) && !v->target) lr_rta_all(t, 0);
  else if (v->kind == LR_ALIAS || v->kind == LR_COPY) {
    h->b ? lr_rta_call_on(t, v->target, h->a, 0) : lr_rta_call(t, v->target, RQ_INST);
    if (v->kind == LR_COPY) lr_rta_copy(t, h, v);
  }
}
static void lr_rta_reach(LrRta *t, int hi) {
  const LrHist *h = &t->r->hist[hi];
  t->hn[hi] += t->hn[hi] < 255;
  if (t->hreach[hi]) return;
  t->hreach[hi] = 1;
  for (int j = 0; j < h->n; j++) lr_rta_version(t, h, &h->v[j]);
}
/* ...its versions made by statement t->s: not one at a later statement of
   region 0, which a call reaches once it is made. The history counts as
   reached once none is left. */
static void lr_rta_reach_by(LrRta *t, int hi) {
  const LrHist *h = &t->r->hist[hi];
  int all = 1;
  t->hn[hi] += t->hn[hi] < 255;
  if (t->hreach[hi]) return;
  for (int j = 0; j < h->n; j++) {
    LoadPoint q = h->v[j].body ? (LoadPoint){ -1, -1 } : elab_point_of(t->c, h->v[j].node);
    if (q.region == 0 && q.seq > t->s) all = 0;
    else lr_rta_version(t, h, &h->v[j]);
  }
  t->hreach[hi] = (unsigned char)all;
}
/* Does call id run where statement t->s does (lr_rta_inplace): a node of the
   statement's own (no def around it), in no lambda and in no block but one that
   runs at once (elab_blocks_run_at_once)? And (lr_rta_once) at no other time:
   the statement in no body that runs again (a loop's)? */
static int lr_rta_inplace(LrRta *t, int id) {
  return t->s < t->r->nst && t->key[id] == t->s && elab_blocks_run_at_once(t->c, id);   /* (the post-load phase has no statement) */
}
static int lr_rta_once(LrRta *t, int id) {
  if (t->s >= t->r->nst) return 0;
  const LrStmt *st = &t->r->st[t->s];
  NodeKind sk = nt_kind(t->c->nt, st->node);
  return st->rep < 0 && !nt_is_while_or_until_kind(sk) && lr_rta_inplace(t, id);
}
/* every name (disp 0: every instance method of E, every singleton
   method), or what the runtime may call back (disp 1: the implicitly
   invoked names, and on class objects its callbacks) */
static void lr_rta_all(LrRta *t, int disp) {
  LoadRecord *r = t->r;
  if (!disp) lr_rta_enter_all(t);   /* require among them */
  if (!disp && !t->allinst) {
    t->allinst = 1;
    for (int i = 0; i < r->nhist; i++)
      if (r->hist[i].a >= LR_MAIN && r->hist[i].a < t->c->nclasses && r->hist[i].name && !r->hist[i].b && r->rinst[r->hist[i].a + 1] != LR_NEVER) lr_rta_reach(t, i);
  }
  if (t->allcls || (disp && t->cb)) return;
  *(disp ? &t->cb : &t->allcls) = 1;
  for (int x = 0; x < r->nnames; x++) {
    const char *n = r->names[x];
    int imp = disp && (method_name_implicitly_invoked(n) || is_method_missing_name(n));
    int how = (!disp || imp || ic_core_callback(n, 1) ? RQ_CLASS : 0) | (imp || (disp && ic_core_callback(n, 0)) ? RQ_INST : 0);
    if (how) lr_rta_call(t, n, how);
  }
}
static void lr_rta_any(LrRta *t) {
  for (int k = LR_MAIN; !t->any && k < t->c->nclasses; k++) lr_rta_add(t, k);
  t->any = 1;
}

/* The class a constant names: the record's answer; else, where the record
   cannot tell (a method body), the one class the program binds that name
   to by headers and builder writes alone (lr_rta_names); LR_CORE for a
   core class the program binds nothing to, or a builder's write the walk
   made no class at (lr_rta_builder) */
/* The key of constant read `read` while the walk runs (read_key_name's,
   in the record's own terms) */
static const char *lr_read_key(Compiler *c, int read) {
  const NodeTable *nt = c->nt;
  if (qualify_reads_pending() && !nt_str(nt, read, "qc_name")) {
    int core = -1, ci = lr_class_ref_at(c, read, &core);
    if (ci >= 0 && core < 0) return c->classes[ci].name;
  }
  return key_name(c, read);
}
static int lr_rta_const(LrRta *t, int node) {
  const NodeTable *nt = t->c->nt;
  const LrDef *d = NULL;
  int k = lr_class_ref_at(t->c, node, NULL), lo = 0, hi = t->ncname;
  const char *nm = lr_written_name(nt, node);
  if (k >= LR_MAIN) return k;
  if (nt_kind(nt, node) == NK_ConstantReadNode && lr_const_at(t->c, node, nm, elab_point_of(t->c, node), &d, LR_KEY_CONST) == ELAB_YES && d && (k = lr_rta_builder(t->c, d->node)) != LR_UNKNOWN_CLASS) return k;
  while (lo < hi) { int mid = (lo + hi) / 2; if (strcmp(t->cname[mid].name, nm) < 0) lo = mid + 1; else hi = mid; }
  if (lo < t->ncname && !strcmp(t->cname[lo].name, nm)) return t->cname[lo].cls;
  return t->ncname >= 0 && (is_builtin_class_name(nm) || is_builtin_module_const_name(nm)) ? LR_CORE : LR_UNKNOWN_CLASS;
}

/* The class self is at call id, when id is a statement's of a class or
   module body (or a builder's block) itself, as elab_self_value_at reads
   it: a bare or `self.` call there is a call on that class.
   LR_UNKNOWN_CLASS elsewhere (a method body, a block run later, the top
   level, a `class << X` body). */
static int lr_rta_self(const LrRta *t, int id) {
  const NodeTable *nt = t->c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv >= 0 && (nt_kind(nt, recv) != NK_SelfNode || nt_pass_flag(nt, recv, NT_PF_SCLASS_VALUE))) return LR_UNKNOWN_CLASS;
  const LrStmt *s = lr_stmt_of(t->r, id);
  if (!s || s->region < 0 || s->frame < 0 || s->up != s->frame) return LR_UNKNOWN_CLASS;
  int f = t->r->st[s->frame].node;
  if (nt_kind(nt, f) == NK_SingletonClassNode || !class_def_opens_frame(nt, f)) return LR_UNKNOWN_CLASS;
  int cls = elab_header_class(t->c, f, NULL, NULL);
  return cls >= 0 ? cls : LR_UNKNOWN_CLASS;
}

/* Does call id register its block as an exit handler (at_exit)? A method of
   the program's of the name, or one a computed name makes, may run the block
   at once. An END's body is the node itself (NK_PostExecutionNode). */
static int lr_handler_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  return nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "block") >= 0 && is_at_exit_name(nt_str(nt, id, "name")) && !lr_named(c, "at_exit");
}

/* Is node b the body of an exit handler: an END, or the block of such a call? */
static int lr_handler_body(Compiler *c, const int *par, int n, int b) {
  NodeKind k = nt_kind(c->nt, b);
  int call = k == NK_BlockNode && b < n ? par[b] : -1;
  return k == NK_PostExecutionNode || (call >= 0 && call < n && nt_ref(c->nt, call, "block") == b && lr_handler_call(c, call));
}

/* Does a call of name make an object of its receiver's class: new,
   allocate, exception, a builder's [] */
static int lr_rta_ctor(const LrRta *t, const char *name) {
  return name && (is_new_name(name) || is_allocate_name(name) || is_exception_ctor_name(name) || (t->builders && is_struct_constructor(name)));
}

/* What new, allocate, a builder's [], exception or raise on recv makes */
static void lr_rta_made(LrRta *t, int id, int recv) {
  const NodeTable *nt = t->c->nt;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  const Scope *v = rk == NK_SelfNode ? comp_scope_of(t->c, id) : NULL;
  int k = nt_is_const_ref_kind(rk) ? lr_rta_const(t, recv) : v && v->is_cmethod ? v->class_id : LR_UNKNOWN_CLASS;
  if (k == LR_CORE || (rk == NK_CallNode && is_class_query(nt_str(nt, recv, "name")) && !lr_defines(t->r, "class"))) return;
  if (k < LR_MAIN || k >= t->c->nclasses) { lr_rta_any(t); return; }
  lr_rta_add(t, k);
  if (!v || t->sub[k + 1]) return;
  t->sub[k + 1] = 1;
  /* a class method's new makes an object of the class self is: k or any
     subclass of it. The subclasses come from the index of the classes by
     superclass, collected before any is added. sub marks the classes whose subclasses are in (or
     are being added by the call that collected them), so a class under
     one is not walked again. */
  int n = 0;
  int *low = sp_xmalloc(sizeof(int) * (size_t)(t->c->nclasses + 1));
  low[n++] = k;
  for (int i = 0; i < n; i++)
    for (int j = t->kid[low[i] + 1]; j < t->kid[low[i] + 2]; j++)
      if (!t->sub[t->kids[j] + 1]) { t->sub[t->kids[j] + 1] = 1; low[n++] = t->kids[j]; }
  for (int i = 1; i < n; i++) lr_rta_add(t, low[i]);
  free(low);
}

/* ...what one value position of a class raise or Timeout.timeout is given
   makes: of a constant, its class; of a message or a constructor's call (a
   node of its own), a core class or the one it makes; of anything else, any
   class */
typedef struct { LrRta *t; int id; } LrRtaRaised;
static int lr_rta_raised(const VpLeaf *leaf, void *ud) {
  LrRtaRaised *x = ud;
  LrRta *t = x->t;
  const NodeTable *nt = t->c->nt;
  NodeKind k = leaf->kind == VPK_EXPR ? nt_kind(nt, leaf->node) : NK_StringNode;
  int d;
  if (leaf->kind == VPK_NIL) return 0;   /* (a TypeError) */
  if (leaf->kind == VPK_EXPR && (nt_is_const_ref_kind(k))) {
    if ((d = lr_rta_const(t, leaf->node)) >= LR_MAIN) lr_rta_call_on(t, "exception", d, 0);
    lr_rta_made(t, x->id, leaf->node);
    lr_rta_call(t, "initialize", RQ_INST);
  }
  else if (leaf->kind != VPK_EXPR || !(k == NK_StringNode || k == NK_InterpolatedStringNode || (k == NK_CallNode && lr_rta_ctor(t, nt_str(nt, leaf->node, "name"))))) {
    lr_rta_call(t, "exception", RQ_CLASS | RQ_INST);
    lr_rta_any(t);
  }
  return 0;
}

/* Call id of `by` on class rc, a constant the record resolves, runs the one
   def the singleton chain of rc holds of the name, when the program makes it
   before the call and nothing else changes the chain (a module extended, a
   visibility word, a removal: more entries of the histories), and the call
   runs where its statement does (elab_blocks_run_at_once): the body has then
   certainly run once its statement is over, if that statement runs for sure
   (LrExt.sure), and the call itself runs whenever the statement does
   (lr_runs_with_stmt). The call that is the only one to reach it, at a
   statement that does not repeat, is the def's one run (LrExt.bind, kept by
   lr_rta_extents). So too a call with no receiver at main's top level (rc
   LR_UNKNOWN_CLASS) of main's def, where it is the name's one version and
   no builtin answers the name ahead of it (lr_hand_on's callee), whatever
   its visibility, and the call runs whenever its statement does. */
static void lr_rta_bind(LrRta *t, int id, const char *by, int rc) {
  LoadRecord *r = t->r;
  const LrDef *d = NULL;
  const LrStmt *st = t->s < r->nst ? &r->st[t->s] : NULL;
  int hi = -1, nv = 0, top = rc == LR_UNKNOWN_CLASS;
  if (top) {
    const LrHist *h = lr_hist(r, LR_MAIN, 0, by, 0);
    if (!h || !h->n || !st || st->frame >= 0 || nt_ref(t->c->nt, id, "receiver") >= 0 || r->defs_computed || builtin_instance_name_known(by) ||
        elab_method_versions(t->c, by) != 1 || !lr_runs_with_stmt(t->c, id))
      return;
    d = &h->v[0], hi = (int)(h - r->hist), nv = h->n;
  }
  for (int a = rc, k = 0; a >= LR_MAIN && a < t->c->nclasses && k < lr_chain_bound(t->c); a = lr_super(t->c, a), k++) {
    const LrClass *kc = lr_class(r, a);
    for (int j = 0; kc && j < kc->nmix; j++) if (elab_mix_on_singleton(kc->mix[j].kind)) return;
    const LrHist *h = lr_hist(r, a, 1, by, 0);
    if (h && h->n) { d = &h->v[0]; hi = (int)(h - r->hist); }
    nv += h ? h->n : 0;
  }
  const LrStmt *dst = d ? lr_stmt_of(r, d->node) : NULL;
  if (nv != 1 || d->kind != LR_DEF || (!top && d->vis != SP_VIS_PUBLIC) || d->body || !st || st->region != 0 || !dst || dst->region != 0 ||
      !lr_rta_inplace(t, id) || lr_stmt_applied(dst, 0, d->may) != 1 || r->at[d->node] >= t->s)
    return;
  LrExt *e = lr_ext_make(t->c, d->node, LR_B_DEF);
  if (e->sure == LR_NEVER && !st->may && !st->partial && !st->kept && lr_runs_with_stmt(t->c, id)) e->sure = t->s;
  if (e->bind < 0 && lr_rta_once(t, id) && !lr_stmt_repeats(r, t->c->nt, (LoadPoint){ 0, t->s, id })) e->bind = id, e->hist = hi;
}

static void lr_rta_node(LrRta *t, int id) {
  const NodeTable *nt = t->c->nt;
  const char *nm, *hook[2], *by;
  NodeKind k = nt_kind(nt, id);
  int recv, an, ac = 0, d;
  const int *av;
  switch (k) {
    case NK_SuperNode: case NK_ForwardingSuperNode:
      d = elab_body_def(t->c, id);
      if (d < 0) lr_rta_all(t, 0);
      else lr_rta_call(t, nt_str(nt, d, "name"), RQ_INST | RQ_CLASS);
      return;
    case NK_DefNode:
      /* a def the record did not record: from here; and a C extension's
         dispatch stub, the way its C code calls the program (a method's,
         an allocator's), which it may from the extension's load on */
      if (lr_def_from(t->r, id) == 0 || nt_int(nt, id, "cext_stub", 0)) lr_rta_unit(t, id);
      /* fallthrough */
    case NK_AliasMethodNode:
      lr_rta_call(t, "method_added", RQ_INST | RQ_CLASS);
      lr_rta_call(t, "singleton_method_added", RQ_INST | RQ_CLASS);
      return;
    case NK_UndefNode:
      lr_rta_call(t, "method_undefined", RQ_INST | RQ_CLASS);
      lr_rta_call(t, "singleton_method_undefined", RQ_INST | RQ_CLASS);
      return;
    case NK_ClassNode: lr_rta_call(t, "inherited", RQ_CLASS); return;
    case NK_ConstantWriteNode: case NK_ConstantPathWriteNode: lr_rta_call(t, "const_added", RQ_CLASS); return;
    case NK_ConstantReadNode: case NK_ConstantPathNode: lr_rta_call(t, "const_missing", RQ_CLASS); return;
    case NK_BlockArgumentNode:
      an = nt_ref(nt, id, "expression");
      nm = an >= 0 && nt_kind(nt, an) == NK_SymbolNode ? nt_str(nt, an, "value") : NULL;
      if (nm) lr_rta_call(t, nm, RQ_INST | RQ_CLASS);
      else lr_rta_all(t, 1);
      if (lr_rta_ctor(t, nm)) {   /* `&:new`: objects of whatever classes are yielded */
        lr_rta_any(t);
        lr_rta_call(t, "initialize", RQ_INST);
      }
      return;
    case NK_CallNode:
      if (lr_handler_call(t->c, id)) lr_rta_handler(t, nt_ref(nt, id, "block"));
      break;
    case NK_PostExecutionNode:
      lr_rta_handler(t, id);
      return;
    case NK_LoadNode:
      lr_rta_loads(t, id, 1);
      /* fallthrough */
    default:
      if (lr_node_runs(t->c, id) == LR_DISPATCH) lr_rta_all(t, 1);
      return;
  }
  nm = nt_str(nt, id, "name");
  recv = nt_ref(nt, id, "receiver");
  an = nt_ref(nt, id, "arguments");
  av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  int rc = nt_is_const_ref_kind(rk) ? lr_rta_const(t, recv)
         : rk == NK_SelfNode ? lr_rta_self(t, id) : LR_UNKNOWN_CLASS;
  int used = 0;   /* (the arguments that name what a send sends) */
  by = nm && is_send_family(nm) ? (ac ? call_sent_name(nt, id, &used) : "")
     : nm && (is_method_object_maker(nm) || is_enumerator_maker(nm)) ? (ac ? vis_arg_name(nt, av[0]) : "") : nm;
  if (!by || (ac && is_code_eval_name(nm)) || is_method_bind_name(by) || is_object_loader(rk == NK_ConstantReadNode ? lr_read_key(t->c, recv) : NULL, by, ac)) {
    lr_rta_all(t, 0);
    lr_rta_any(t);
    return;
  }
  if (ac && is_method_naming_call(nm) && !vis_arg_name(nt, av[0])) lr_rta_all(t, 0);   /* a method of a name not known: any name's, though it makes no object */
  if (!lr_call_on_literals(t->c, id)) lr_rta_all(t, 1);
  if (by != nm) lr_rta_call(t, nm, RQ_INST | RQ_CLASS);   /* send itself, which the program may define */
  if (rk == NK_SymbolNode && is_proc_conversion_name(nm)) lr_rta_call(t, nt_str(nt, recv, "value"), RQ_INST | RQ_CLASS);
  /* inject(:op) and inject(init, :op) call the method the Symbol names on the elements, as `&:op` does */
  if (is_reduce_alias(nm) && ac >= 1 && ac <= 2 && nt_kind(nt, av[ac - 1]) == NK_SymbolNode && nt_str(nt, av[ac - 1], "value"))
    lr_rta_call(t, nt_str(nt, av[ac - 1], "value"), RQ_INST | RQ_CLASS);
  if (is_refine_name(nm)) {   /* a refinement's methods: the refining module's, live from here */
    int m = id;
    for (int np; m >= 0 && m < t->n && nt_kind(nt, m) != NK_ModuleNode;) m = elab_node_parents(t->c, &np)[m];
    if (m >= t->n) m = -1;
    if ((m = m >= 0 ? elab_header_class(t->c, m, NULL, NULL) : LR_UNKNOWN_CLASS) >= 0) lr_rta_add(t, m);
    else lr_rta_any(t);
  }
  if ((rc >= LR_MAIN || rk == NK_SelfNode) && by == nm) lr_rta_bind(t, id, by, rc);
  if (rc >= LR_MAIN) lr_rta_call_on(t, by, rc, by == nm && lr_rta_once(t, id));   /* a method called, sent or made a callable by its name */
  else lr_rta_call(t, by, RQ_INST | RQ_CLASS);
  if (lr_rta_ctor(t, by)) {
    lr_rta_made(t, id, recv);
    lr_rta_call(t, "initialize", RQ_INST);
  }
  /* raise makes an object of a class it is given, or a core one of a
     message; Timeout.timeout one of its klass: of each value position of
     that argument (`raise(n > 8 ? NotImplementedError : ArgumentError, m)`) */
  int ka = is_raise_alias(by) ? 0 : rk == NK_ConstantReadNode && is_timeout_call(lr_read_key(t->c, recv), by) ? 1 : -1;
  if (ka >= 0 && ka < ac) {
    LrRtaRaised x = { t, id };
    for_each_value_position(nt, av[ka], 0, lr_rta_raised, &x);
  }
  /* a module mixed in by a call the record does not hold as a class's
     (on an object, in a method body): its methods have instances (a
     send's modules follow the names it sends, which name no module) */
  for (int i = used; is_mixin_call(by) && (rk != NK_SelfNode || elab_body_def(t->c, id) >= 0) && i < ac; i++) {
    int m = nt_is_const_ref_kind(nt_kind(nt, av[i])) ? lr_rta_const(t, av[i]) : LR_UNKNOWN_CLASS;
    if (m >= 0) lr_rta_add(t, m);
    else lr_rta_any(t);
  }
  for (int sg = 0; sg < 2; sg++)
    for (int i = definition_form_hooks(by, sg, hook) - 1; i >= 0; i--) lr_rta_call(t, hook[i], RQ_INST | RQ_CLASS);
}

/* The constants the program binds by class and module headers and builder
   writes alone, sorted, each with its one class (LR_CORE: a builder's no
   header reopens; LR_UNKNOWN_CLASS: bound otherwise too, or to two);
   none (ncname -1) when the program sets or removes a constant by a call */
static int lr_rta_name_cmp(const void *a, const void *b) {
  return strcmp(((const LrRtaName *)a)->name, ((const LrRtaName *)b)->name);
}
static void lr_rta_names(LrRta *t) {
  const NodeTable *nt = t->c->nt;
  int n = 0, m = 0;
  t->cname = sp_xmalloc(sizeof *t->cname * (size_t)t->n + 1);
  for (int id = 0; id < t->n; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *cn = k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    int path = k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathOperatorWriteNode;
    if (nt_is_class_or_mod_kind(k))
      t->cname[n++] = (LrRtaName){ lr_written_name(nt, nt_ref(nt, id, "constant_path")), elab_header_class(t->c, id, NULL, NULL) };
    else if (path || k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode || k == NK_ConstantOperatorWriteNode) {
      int b = lr_rta_builder(t->c, id);
      t->cname[n++] = (LrRtaName){ lr_written_name(nt, path ? nt_ref(nt, id, "target") : id), b != LR_UNKNOWN_CLASS ? b : lr_class_of(t->c, &(LrDef){ .node = id }, NULL) };
    }
    if ((cn && (is_const_set_name(cn) || is_remove_const_name(cn))) || (n && !t->cname[n - 1].name)) { t->ncname = -1; return; }
  }
  qsort(t->cname, (size_t)n, sizeof *t->cname, lr_rta_name_cmp);
  for (int i = 0; i < n; i++)   /* a name bound to two classes, or otherwise too: unknown */
    if (m && !strcmp(t->cname[m - 1].name, t->cname[i].name)) { if (t->cname[m - 1].cls != t->cname[i].cls) t->cname[m - 1].cls = LR_UNKNOWN_CLASS; }
    else t->cname[m++] = t->cname[i];
  t->ncname = m;
}

static void lr_rta_entry(const char *cls, const char *meth, void *ud) {
  LrRta *t = ud;
  int k = comp_class_for_ext_entry(t->c, cls);
  if (k >= 0) lr_rta_chain(t, meth, k, 0);
}

/* What lr_rta found of each def: its count (LrExt.count) is ZERO when no run
   reaches it, ONCE when one call that runs once reached it alone and no other
   call of the name is in the program (the history was reached once, by that call:
   not by a send, a method object, a dispatch), else MANY */
static void lr_rta_extents(LrRta *t) {
  LoadRecord *r = t->r;
  int *ncall = NULL;
  for (int i = 0; i < r->next; i++) {
    LrExt *e = &r->ext[i];
    if (e->body != LR_B_DEF) continue;
    e->count = e->from == LR_NEVER ? LR_CNT_ZERO : LR_CNT_MANY;
    if (e->bind < 0 || t->hn[e->hist] != 1 || r->hist[e->hist].n != 1) continue;
    if (!ncall) {
      ncall = sp_xcalloc((size_t)r->nnames + 1, sizeof *ncall);
      NT_FOREACH_KIND(t->c->nt, NK_CallNode, id) {
        const char *nm[2];
        for (int q = call_node_names(t->c, id, nm) - 1; q >= 0; q--) {
          int x = nm[q] ? lr_name_ix(r, nm[q]) : -1;
          if (x >= 0) ncall[x]++;
        }
      }
    }
    int x = lr_name_ix(r, r->hist[e->hist].name);
    if (x >= 0 && ncall[x] == 1) e->count = LR_CNT_ONCE;
  }
  free(ncall);
}

/* The code reached at statement t->s and not scanned yet: each body first
   reached (lr_rta_unit), and each region entered (lr_rta_enter), whose
   statements' nodes are one run of the groups */
static void lr_rta_drain(LrRta *t) {
  const LoadRecord *r = t->r;
  for (;;) {
    int lo, hi;
    if (t->nstack) { lo = r->nst + t->stack[--t->nstack]; hi = lo + 1; }
    else if (t->npend) { int k = t->pend[--t->npend]; lo = r->rend[k - 1]; hi = r->rend[k]; }
    else return;
    for (int j = t->ustart[lo]; j < t->ustart[hi]; j++) lr_rta_node(t, t->ulist[j]);
  }
}

static void lr_rta(Compiler *c) {
  LoadRecord *r = c->lrec;
  int np;
  const int *par = elab_node_parents(c, &np);   /* (the map's own parents: in a frame, a node appended since stands where it was linked) */
  LrRta t = { .c = c, .r = r, .n = c->nt->count < r->n ? c->nt->count : r->n, .allreg = r->nregion < 2 };
  int n = t.n, ncl = c->nclasses + 1, nk = r->nst + 2 * n;   /* (a unit for each def, and for each exit handler's block: n + the block) */
  t.key = sp_xmalloc(sizeof(int) * (size_t)(7 * n + r->nst + 2 + r->nhist + ncl + r->nregion));
  t.hreach = sp_xcalloc((size_t)(2 * r->nhist + r->nnames + 3 * ncl + 2 * n + r->nregion) + 1, 1);
  t.ustart = t.key + n; t.ulist = t.ustart + nk + 2; t.stack = t.ulist + n; t.hq = t.stack + 2 * n; t.hnext = t.hq + n; t.hfirst = t.hnext + r->nhist; t.pend = t.hfirst + ncl;
  t.hn = t.hreach + r->nhist; t.rq = t.hn + r->nhist; t.sub = t.rq + r->nnames; t.ext = t.sub + ncl; t.seen = t.ext + ncl; t.rbits = t.seen + 2 * n;
  r->post = (unsigned char)(g_ext_entries != 0);
  for (int i = 0; i < n && !r->post; i++)   /* (any handler, reached or not: code the record cannot follow may run it) */
    r->post = nt_kind(c->nt, i) == NK_PostExecutionNode || lr_handler_call(c, i);
  for (int i = 0; i < n; i++) {   /* each node's innermost def, or exit handler's block (n + it) (the def itself is its outer one's) */
    int p = par[i], o;
    while (p >= 0 && p < n && p > i && nt_kind(c->nt, p) != NK_DefNode && !lr_handler_body(c, par, n, p)) p = par[p];
    t.key[i] = p < 0 || p >= n ? -1 : nt_kind(c->nt, p) == NK_DefNode ? p : lr_handler_body(c, par, n, p) ? n + p : t.key[p];
    /* (a node of a copy no file's root reaches, a method body a pass
       cloned: the def of the node it copies, where the frame places it,
       lr_plan_place) */
    if (p < 0 && (o = nt_clone_source(c->nt, i)) >= 0 && o < i) t.key[i] = t.key[o];
  }
  for (int i = 0; i < n; i++)   /* grouped: a def's nodes; the others by their statement */
    t.key[i] = t.key[i] >= 0 ? r->nst + t.key[i] : r->at[i] >= 0 ? r->at[i] : -1;
  memset(t.ustart, 0, sizeof(int) * (size_t)(nk + 2));
  for (int i = 0; i < n; i++) if (t.key[i] >= 0) t.ustart[t.key[i] + 2]++;
  for (int i = 1; i < nk + 2; i++) t.ustart[i] += t.ustart[i - 1];
  for (int i = 0; i < n; i++) if (t.key[i] >= 0) t.ulist[t.ustart[t.key[i] + 1]++] = i;
  for (int k = 0; k < ncl; k++) { t.hfirst[k] = -1; r->rinst[k] = LR_NEVER; }
  t.kid = sp_xcalloc((size_t)(2 * ncl + 2), sizeof(int));
  t.kids = t.kid + ncl + 2;
  for (int k = 0; k < c->nclasses; k++) { int p = lr_super(c, k); if (p >= LR_MAIN && p < c->nclasses) t.kid[p + 3]++; }
  for (int i = 1; i < ncl + 2; i++) t.kid[i] += t.kid[i - 1];
  for (int k = 0; k < c->nclasses; k++) { int p = lr_super(c, k); if (p >= LR_MAIN && p < c->nclasses) t.kids[t.kid[p + 2]++] = k; }
  for (int i = r->nhist - 1; i >= 0; i--) {
    const LrHist *h = &r->hist[i];
    if (h->a < LR_MAIN || !h->name || h->a >= c->nclasses) continue;
    for (int j = 0; j < h->n; j++) {   /* (each def's body, and each define_method block's, runs from the call that reaches it) */
      int b = h->v[j].kind == LR_DEFINE_METHOD && h->v[j].node < n ? nt_ref(c->nt, h->v[j].node, "block") : -1;
      if (h->v[j].kind == LR_DEF && h->v[j].node < n) lr_ext_make(c, h->v[j].node, LR_B_DEF)->from = LR_NEVER;
      else if (b >= 0 && nt_kind(c->nt, b) == NK_BlockNode) {
        LrExt *e = lr_ext_make(c, b, LR_B_BLOCK);
        e->from = LR_NEVER;
        e->dm = 1;
      }
    }
    if (!h->b) { t.hnext[i] = t.hfirst[h->a + 1]; t.hfirst[h->a + 1] = i; }
  }
  for (int k = LR_MAIN; k < c->nclasses; k++) {
    LrClass *kc = lr_class(r, k);
    for (int j = 0; kc && j < kc->nmix; j++)
      if (elab_mix_on_singleton(kc->mix[j].kind)) lr_rta_ext(&t, lr_later(c, &kc->mix[j].mod, kc->mix[j].ref), 0);
  }
  NT_FOREACH_KIND(c->nt, NK_CallNode, b)
    if (class_def_is_record_call(c->nt, b)) t.builders = 1;
  lr_rta_names(&t);
  lr_rta_add(&t, LR_MAIN);
  for (int k = 0; k < c->nclasses; k++) if (c->classes[k].is_builtin_const) lr_rta_add(&t, k);
  for (int k = 1; k < r->nregion; k++) r->rentry[k] = LR_NEVER;
  NT_FOREACH_KIND(c->nt, NK_LoadNode, id)   /* a region no keyed require names, in any body: from the start */
    if (id < n && t.key[id] >= 0) lr_rta_loads(&t, id, 0);
  for (int k = 1; k < r->nregion; k++) if (!t.rbits[k]) lr_rta_enter(&t, k);
  lr_rta_drain(&t);
  for (t.s = 0; t.s < r->rend[0]; t.s++)
    for (int i = t.ustart[t.s]; i < t.ustart[t.s + 1]; i++) {
      lr_rta_node(&t, t.ulist[i]);
      lr_rta_drain(&t);
    }
  /* The post-load phase: the exit handlers registered (lr_rta_handler) run once the load is over, and the host calls each
     --ext-entry (Module.method, a class method). What they reach is reached again, from the end of the load: a body
     no load statement reached starts there (LR_POST), and one the load reached too may also run there (LoadRecord.post). */
  t.s = LR_POST;
  memset(t.seen, 0, (size_t)n);   /* (the defs' marks; the handlers' stay) */
  memset(t.hreach, 0, (size_t)r->nhist);
  memset(t.rq, 0, (size_t)r->nnames);
  t.allinst = t.cb = t.allcls = 0;
  ext_entries_each(lr_rta_entry, &t);
  lr_rta_drain(&t);
  for (int h = 0; h < t.nhq; h++) {   /* (a handler registered in one that runs, or by an entry, is queued as it is scanned) */
    t.stack[t.nstack++] = n + t.hq[h];
    lr_rta_drain(&t);
  }
  lr_rta_extents(&t);
  free(t.key); free(t.hreach); free(t.cname); free(t.kid);
}

/* Add to each statement that loads a file of another region (lr_load_regions)
   what that region runs: the union of the run bits of its statements, itself
   including those of the regions its own statements load, so a region that
   only dispatches makes a require of it dispatch, not run. The loading nodes
   and the regions they read are collected once; a region's bits (rr; rr[0],
   all regions' for an open set) only grow, each at most twice, and each time
   they do only the loads that read the region are visited again (rd, by
   region), so the work is linear in the loads whatever their order. */
static void lr_region_runs(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (r->nregion < 2) return;
  int nr = r->nregion, ncand = 0, nstack = 0, *cand = malloc(sizeof(int) * (size_t)(r->n + 1)), *est = sp_xmalloc(sizeof(int) * (size_t)(r->n + 2));
  LrLoads t = { c, NULL, 0, NULL, 0, 0 };
  if (!cand || !est) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  if (c->nautoloads) {
    t.au = sp_xmalloc(sizeof *t.au * (size_t)c->nautoloads);
    for (int k = 0; k < c->nautoloads; k++) t.au[t.nau++] = &c->autoloads[k];
    qsort(t.au, (size_t)t.nau, sizeof *t.au, lr_au_cmp);
  }
  for (int id = 0; id < r->n; id++) {
    NodeKind k = nt_kind(c->nt, id);
    if (r->at[id] < 0 || (r->bits[id] & LR_LATE) || (k != NK_LoadNode && !(t.nau && nt_kind_is_constant(k)))) continue;
    est[ncand] = t.nedge;
    lr_load_regions(&t, id);
    if (t.nedge > est[ncand]) cand[ncand++] = id;   /* (a node that reads no region is overwritten by the next) */
  }
  est[ncand] = t.nedge;
  unsigned char *rr = sp_xcalloc((size_t)nr, 1), *b = sp_xcalloc((size_t)ncand + 1, 1), *queued = sp_xcalloc((size_t)nr, 1);
  int *rd = sp_xmalloc(sizeof(int) * (size_t)(t.nedge + 1)), *off = sp_xcalloc((size_t)nr + 1, sizeof *off);
  int *fill = sp_xcalloc((size_t)nr, sizeof *fill), *stack = sp_xmalloc(sizeof(int) * (size_t)nr);
  for (int j = 0; j < t.nedge; j++) off[t.edge[j] + 1]++;
  for (int g = 0; g < nr; g++) off[g + 1] += off[g];
  for (int i = 0; i < ncand; i++)
    for (int j = est[i]; j < est[i + 1]; j++) rd[off[t.edge[j]] + fill[t.edge[j]]++] = i;
  for (int s = 0; s < r->nst; s++)
    if (r->st[s].region > 0) rr[r->st[s].region] |= r->st[s].runs, rr[0] |= r->st[s].runs;
  for (int g = 0; g < nr; g++) if (rr[g]) queued[g] = 1, stack[nstack++] = g;
  while (nstack) {
    int h = stack[--nstack];
    queued[h] = 0;
    for (int j = off[h]; j < off[h + 1]; j++) {
      int i = rd[j], g = r->st[r->at[cand[i]]].region;
      unsigned char nb = b[i] | rr[h];
      if (nb == b[i]) continue;
      b[i] = nb;
      int grows[2] = { g, 0 };   /* the statement's region grows, and all regions' */
      for (int q = 0; g > 0 && q < 2; q++) {
        int x = grows[q];
        if ((rr[x] | nb) == rr[x]) continue;
        rr[x] |= nb;
        if (!queued[x]) queued[x] = 1, stack[nstack++] = x;
      }
    }
  }
  for (int i = 0; i < ncand; i++) r->st[r->at[cand[i]]].runs |= b[i];
  free(cand); free(est); free(t.au); free(t.edge); free(rr); free(b); free(queued); free(rd); free(off); free(fill); free(stack);
}

/* Each statement's run bit and the count before it (LrStmt.runs, nrun),
   for the map's build, and each region's end. A statement runs code of
   the program's when a node of its own does (LR_RUN), or may when it
   dispatches once the program's code has run (made an object or a
   callable, defined a method by a computed name): from the first
   statement of region 0 that runs it on, and in any other region, which
   runs at a time not known. Before it only a method the runtime calls by
   itself that is there for any object can run: main's, Object's, a
   singleton's or a builtin class's, or one with a module mixed into one
   of those (global). */
static void lr_extents(Compiler *c);
/* The classes a region makes (LoadRecord.rmade): a program class or module
   made (its def_node: a header, a builder's write) in a region other than
   region 0, every body of which (LrClass.open) stands there too. Nothing
   reaches it before the statement that makes it runs: a call on it, `new`,
   a subclass, a reopening, const_get and an autoload's reach all name its
   constant, which only that statement writes. So too a class an autoload's
   region opens, whose constant the autoload registers (lr_autoload_region).
   What the region makes on the class, or on one nested in it, keeps its
   point. That orders it right against a call from another region where the
   region runs to its end once entered; a region that raises before its
   later defs (with the raise rescued), that calls back into another
   region's code before them, or an autoload of a constant already defined,
   which never loads the file, are not told apart from it (master answers
   them the same way). */
static int lr_autoload_region(Compiler *c, int header, int g);
static void lr_region_classes(Compiler *c) {
  LoadRecord *r = c->lrec;
  for (int k = 0; k < c->nclasses && k + 1 < r->ncls; k++) {
    const LrClass *kc = lr_class(r, k);
    int d = c->classes[k].def_node, e = d >= 0 && d < r->n ? r->at[d] : -1, g = e >= 0 ? r->st[e].region : 0, auto_g = 0;
    if (!kc || !kc->nopen || kc->vconst || c->classes[k].is_builtin_const) continue;
    for (int i = 0; i < kc->nopen; i++) {
      int o = kc->open[i].node, oe = o >= 0 && o < r->n ? r->at[o] : -1, og = oe >= 0 ? r->st[oe].region : 0;
      if (og != g) g = 0;
      if (og > 0 && !auto_g && lr_autoload_region(c, o, og)) auto_g = og;
    }
    r->rmade[k + 1] = g > 0 ? g : auto_g;
  }
}
/* Does an autoload register the constant header node `header` (of region g)
   opens, naming g's file: every reach of the constant, another header of
   it too, loads that file first, so the class's methods g makes have run
   before any call of another region reaches them */
static int lr_autoload_region(Compiler *c, int header, int g) {
  LoadRecord *r = c->lrec;
  const char *leaf;
  int owner;
  elab_header_class(c, header, &owner, &leaf);
  const LrHist *h = owner >= LR_MAIN && leaf ? lr_hist(r, LR_KEY_AUTO, lr_const_owner(owner), leaf, 0) : NULL;
  for (int k = 0; h && k < c->nautoloads; k++) {
    int f = c->autoloads[k].file, root = f > 0 && f < nt_nroots(c->nt) ? nt_root(c->nt, f) : -1;
    if (c->autoloads[k].slot == (int)(h - r->hist) + 1 && root >= 0 && root < r->n && r->at[root] >= 0 && r->st[r->at[root]].region == g) return 1;
  }
  return 0;
}
static void lr_run_points(Compiler *c) {
  LoadRecord *r = elab_fresh(c);
  if (lr_runs_ready(c, r)) return;
  if (r->ext_building) { fprintf(stderr, "spinel: internal error: the run points are read while they are built\n"); abort(); }
  r->next = 0;   /* (the extents of the last run points are of statements that moved) */
  free(r->cread); r->cread = NULL; r->ncread = 0; r->creach = -1;   /* (before any read: lr_const_reads and lr_const_reached, whose -1 means not asked yet, build them again) */
  if (r->extix) memset(r->extix, 0, sizeof(int) * (size_t)r->cextix);
  int implicit = 0, global = 0, seen = 0, n = 0;
  for (int i = 0; i < r->nhist && !global; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < LR_MAIN || !(method_name_implicitly_invoked(h->name) || is_method_missing_name(h->name))) continue;
    implicit = 1;
    global = h->a == LR_MAIN || h->b || c->classes[h->a].is_builtin_const;
  }
  for (int k = LR_MAIN; implicit && !global && k + 1 < r->ncls; k++) {
    const LrClass *kc = lr_class(r, k);
    for (int j = 0; kc && j < kc->nmix && !global; j++)
      global = k == LR_MAIN || c->classes[k].is_builtin_const || elab_mix_on_singleton(kc->mix[j].kind);
  }
  r->rend = sp_xrealloc(r->rend, sizeof(int) * (size_t)r->nregion);
  r->defs_computed = 0;
  NT_FOREACH_KIND(c->nt, NK_CallNode, b) {
    const char *bn = nt_str(c->nt, b, "name");
    if (!bn || !is_method_naming_call(bn)) continue;
    int ac; const int *av = nt_call_args(c->nt, b, &ac);
    if (ac && !vis_arg_name(c->nt, av[0])) { r->defs_computed = 1; break; }
  }
  for (int s = 0; s < r->nst; s++) r->st[s].runs = 0;
  for (int id = 0; id < r->n; id++) {
    int st = r->at[id];
    if (st >= 0 && !(r->bits[id] & LR_LATE) && !(r->st[st].runs & LR_RUN)) {
      r->st[st].runs |= (unsigned char)lr_node_runs(c, id);
    }
  }
  lr_region_runs(c);
  for (int s = 0; s < r->nst; s++) {
    LrStmt *e = &r->st[s];
    seen |= e->region != 0;
    e->runs = (e->runs & LR_RUN) || ((e->runs & LR_DISPATCH) && (global || seen));
    e->nrun = n;
    seen |= e->runs;
    n += e->runs;
    r->rend[e->region] = s + 1;
  }
  r->nrun = n;
  free(r->rinst); free(r->rentry); free(r->rmade);
  r->rinst = sp_xcalloc((size_t)(r->ncls > c->nclasses ? r->ncls : c->nclasses + 1) + 1, sizeof(int));
  r->rmade = r->nregion > 1 ? sp_xcalloc((size_t)c->nclasses + 1, sizeof(int)) : NULL;   /* (one region: no version takes a region's extent) */
  r->rentry = sp_xcalloc((size_t)r->nregion, sizeof(int));
  if (!r->rinst || !r->rentry || (r->nregion > 1 && !r->rmade)) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  if (r->rmade) lr_region_classes(c);
  r->ext_building = 1;
  lr_rta(c);
  lr_extents(c);
  r->ext_building = 0;
  r->runs_of = r->plan_depth ? 1 : r->builds;
  r->runs_ncls = c->nclasses;
  r->runs_hgen = r->hgen;
}

/* The statement of region 0 that code of statement e (of any region) starts
   on: its own, or the entry of the region it is in (lr_rta's rentry) */
static int lr_ext_stmt(const LoadRecord *r, int e) {
  return e < 0 ? 0 : r->st[e].region == 0 ? e : r->st[e].region > 0 ? r->rentry[r->st[e].region] : 0;
}
/* The literal receiver's kind in the iterator rows' terms (a boxed Array's, a
   Hash's, an Integer's), TY_UNKNOWN for no literal and for one the rows do not
   count; *n is the elements an Array or Hash literal holds, -1 for not known
   (a splat) */
static TyKind lr_literal_row_kind(const NodeTable *nt, int rv, long long *n) {
  NodeKind k = rv >= 0 ? nt_kind(nt, rv) : NK_NilNode;
  *n = -1;
  if (k == NK_ArrayNode || k == NK_HashNode) {
    if (k == NK_ArrayNode ? nt_array_has_splat(nt, rv) : nt_hash_has_splat(nt, rv)) return TY_UNKNOWN;
    int m = 0;
    nt_arr(nt, rv, "elements", &m);
    *n = m;
    return k == NK_ArrayNode ? TY_POLY_ARRAY : TY_POLY_POLY_HASH;
  }
  return k == NK_IntegerNode ? TY_INT : TY_UNKNOWN;
}
/* How often the in-place block of `call` runs, from its row (iter_row_runs) on
   a literal receiver the record proves builtin (blk_now), or on any (tap, then),
   or on none (Kernel's: catch): LR_CNT_*, and *sure when it certainly runs at
   least once: a row that runs its block once per element (IR_EACH) on a literal
   of some, a count by the receiver's value of one or more, a row that runs it
   once. A row that may skip its block (IR_ELEMS) counts the elements as its
   most. A class_eval's or a class builder's block runs once. */
static int lr_block_count(Compiler *c, int call, int blk_now, int *sure) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int rv = nt_ref(nt, call, "receiver"), an = nt_ref(nt, call, "arguments"), ac = 0;
  long long n = -1;
  if (an >= 0) nt_arr(nt, an, "arguments", &ac);
  *sure = 0;
  if (elab_opens_frame(nt, call)) return *sure = 1, LR_CNT_ONCE;
  TyKind rt = rv < 0 ? BOP_KERNEL : blk_now ? lr_literal_row_kind(nt, rv, &n) : TY_UNKNOWN;
  IterRuns ir = iter_row_runs(rt, nm, ac);
  if (ir == IR_ONCE) return *sure = 1, LR_CNT_ONCE;
  if (ir == IR_COUNT_RECV) n = nt_int(nt, rv, "value", 0);
  else if ((ir != IR_EACH && ir != IR_ELEMS) || n < 0) return LR_CNT_MANY;   /* (a receiver's elements are known only of a literal) */
  *sure = n >= 1 && ir != IR_ELEMS;
  return n <= 0 ? LR_CNT_ZERO : n == 1 ? LR_CNT_ONCE : LR_CNT_MANY;
}
static void lr_ext_time(Compiler *c, const int *par, int n, int i);
/* The extent entry of the innermost body around node, not node itself: a
   def's, a lambda's, an END's or a block's; -1 at none */
static int lr_ext_around(const LoadRecord *r, const NodeTable *nt, const int *par, int n, int node) {
  for (int p = node >= 0 && node < n ? par[node] : -1; p >= 0 && p < n; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if ((k == NK_DefNode || k == NK_LambdaNode || k == NK_PostExecutionNode || k == NK_BlockNode) && p < r->cextix && r->extix[p]) return r->extix[p] - 1;
  }
  return -1;
}
/* Is the value of node x thrown away: a statement before the last of its list,
   a loop's body or an effect clause, the program's value, or a class or module
   body's whose own value is? */
static int lr_value_dropped(const NodeTable *nt, const int *par, int x) {
  for (VpUp up;;) {
    VpUpKind k = vp_climb(nt, par, x, VPS_ALL, &up);
    if (k == VPU_DROPPED || k == VPU_ROOT) return 1;
    if (k != VPU_ENDED) return 0;
    NodeKind pk = nt_kind(nt, up.parent);
    if (pk == NK_ProgramNode || vp_up_loop(nt, &up) >= 0 || vp_up_effect_clause(nt, &up)) return 1;
    if (!nt_is_module_body_kind(pk)) return 0;
    x = up.parent;
  }
}
/* Does a call of a method named n, once it is a Method or an alias, reach a
   constant past the program's reads: one that reaches constants by a name,
   evaluates code, sends, or makes a Method? */
static int lr_reaching_target(const char *n) {
  return is_const_reaching_name(n) || is_code_eval_name(n) || is_send_family(n) || is_method_object_maker(n);
}
/* Does the program reach a constant, or an object, past the reads its syntax
   shows (lr_closure_sites): a call of a name is_const_reaching_name gives, a
   class_eval or instance_eval of a String, either through a send of a literal
   name (call_sent_name) or a `&:name` block; a Method made of, or an alias
   (`alias`, alias_method) taken of, a method lr_reaching_target names; a
   send, a Method or an alias_method of a name no literal gives; a load of
   code the record has not read (elab_runs_unseen). Asked once per run
   points (LoadRecord.creach). */
static int lr_const_reached(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (r->creach >= 0) return r->creach;
  int *ids = NULL, m = 0, reach = elab_runs_unseen(c);
  int (*const preds[])(const char *) = { is_const_reaching_name, is_code_eval_name, is_send_family, is_method_object_maker, is_alias_method_name };
  for (int q = 0; q < 5 && !reach; q++, free(ids), ids = NULL) {
    m = an_calls_named_if(c, preds[q], nt->count, &ids);
    for (int k = 0; k < m && !reach; k++) {
      int used = 0, ac = 0;
      const int *av = call_args(nt, ids[k], &ac);
      const char *nm = call_sent_name(nt, ids[k], &used);
      int alias = is_alias_method_name(nm);
      if (nm && (alias || is_method_object_maker(nm))) {   /* (the method it takes: alias_method's second argument, a Method maker's first) */
        const char *on = used + alias < ac ? vis_arg_name(nt, av[used + alias]) : alias ? NULL : "";
        reach = !on || (alias && !vis_arg_name(nt, av[used])) || lr_reaching_target(on);
      }
      else reach = !nm || is_const_reaching_name(nm) || (is_code_eval_name(nm) && nt_ref(nt, ids[k], "block") < 0);
    }
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, a) {
    int on = nt_ref(nt, a, "old_name");
    const char *onm = on >= 0 ? vis_arg_name(nt, on) : NULL;
    reach |= !onm || lr_reaching_target(onm);
  }
  NT_FOREACH_KIND(nt, NK_BlockArgumentNode, b) {
    int x = nt_ref(nt, b, "expression");
    const char *sn = x >= 0 && nt_kind(nt, x) == NK_SymbolNode ? vis_arg_name(nt, x) : NULL;
    reach |= sn && (is_const_reaching_name(sn) || is_send_family(sn) || is_method_object_maker(sn) || is_alias_method_name(sn));
  }
  return r->creach = (signed char)reach;
}
/* The constant name a node reads, for lr_closure_sites: a read (a path not
   a write's target) gives its name with *opens 0; an op-write (`X ||= v`, a
   path's too) reads it as well, *opens 1; NULL for any other node */
static const char *lr_const_read(const NodeTable *nt, const int *par, int n, int x, int *opens) {
  *opens = 0;
  switch (nt_kind(nt, x)) {
    case NK_ConstantReadNode:
      return lr_written_name(nt, x);
    case NK_ConstantPathNode:
      return par[x] >= 0 && par[x] < n && nt_kind(nt, par[x]) == NK_ConstantPathWriteNode && nt_ref(nt, par[x], "target") == x ? NULL : lr_written_name(nt, x);
    case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantOperatorWriteNode:
      *opens = 1;
      return lr_written_name(nt, x);
    case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode: case NK_ConstantPathOperatorWriteNode:
      *opens = 1;
      return lr_written_name(nt, nt_ref(nt, x, "target"));
    default:
      return NULL;
  }
}
static int lr_cread_cmp(const void *a, const void *b) {
  return strcmp(((const struct LrCRead *)a)->name, ((const struct LrCRead *)b)->name);
}
/* The program's constant reads by name (lr_const_read), sorted, made once per
   run points (LoadRecord.cread) */
static void lr_const_reads(Compiler *c, const int *par, int n) {
  LoadRecord *r = c->lrec;
  if (r->cread) return;
  int cap = 64, opens;
  r->cread = sp_xmalloc(sizeof *r->cread * (size_t)cap);
  for (int x = 0; x < n; x++) {
    const char *nm = lr_const_read(c->nt, par, n, x, &opens);
    if (!nm) continue;
    if (r->ncread == cap) r->cread = sp_xrealloc(r->cread, sizeof *r->cread * (size_t)(cap *= 2));
    r->cread[r->ncread++] = (struct LrCRead){ nm, x, (unsigned char)opens };
  }
  qsort(r->cread, (size_t)r->ncread, sizeof *r->cread, lr_cread_cmp);
}
/* Every call that may run closure v (a lambda, the call that makes a Proc of
   its block), into sites[0..cap): where its value goes, a local's reads
   (lr_value_runs, every) or, written to a constant whose own value is
   dropped, each read of a constant of that name anywhere (lr_const_reads),
   each the receiver of an invoke (lr_closure_use, every; a read of another
   constant of the name only adds a site). -1 where the set is not closed:
   another use, a write that reads the constant, a program that reaches
   constants or objects past its syntax (lr_const_reached), past cap. */
static int lr_closure_sites(Compiler *c, const int *par, int n, int v, int *sites, int cap) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  VpUp up;
  if (lr_const_reached(c)) return -1;
  VpUpKind k = vp_climb(nt, par, v, VPS_ALL, &up);
  NodeKind wk = k == VPU_ENDED ? nt_kind(nt, up.parent) : NK_NilNode;
  if (wk != NK_ConstantWriteNode && wk != NK_ConstantPathWriteNode) return lr_value_runs(c, par, n, v, lr_closure_use, 1, NULL, sites, cap);
  const char *cn = lr_written_name(nt, wk == NK_ConstantPathWriteNode ? nt_ref(nt, up.parent, "target") : up.parent);
  if (!cn || !lr_value_dropped(nt, par, up.parent)) return -1;
  lr_const_reads(c, par, n);
  int lo = 0, hi = r->ncread, ns = 0, m;
  while (lo < hi) { int mid = (lo + hi) / 2; if (strcmp(r->cread[mid].name, cn) < 0) lo = mid + 1; else hi = mid; }
  for (int j = lo; j < r->ncread && !strcmp(r->cread[j].name, cn); j++) {
    if (r->cread[j].opens || (m = lr_closure_use(c, par, n, r->cread[j].node, NULL, 1, sites + ns, cap - ns)) < 0) return -1;
    ns += m;
  }
  return ns;
}
/* A closure's from and count (entry i, v its value: lr_closure_sites) from the
   calls that invoke it, where they are all known: the first statement one may
   run on, past the statement that makes it; ZERO with none that may run;
   ONCE for one that runs once (lr_ext_time's reading of a block's call, and no
   loop between the call and its statement) into a body with no redo. A call in the closure's own body
   runs only once it runs. */
static void lr_closure_time(Compiler *c, const int *par, int n, int i, int v) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  int sites[16], ns = lr_closure_sites(c, par, n, v, sites, 16), from = LR_NEVER, runs = 0, once = 1;
  if (ns < 0) return;
  for (int q = 0; q < ns; q++) {
    int s = sites[q], o = lr_ext_around(r, nt, par, n, s);
    if (o == i) { once = 0; continue; }   /* (its own call: a run again) */
    if (o >= 0) lr_ext_time(c, par, n, o);
    int ofrom = o >= 0 ? r->ext[o].from : 0, ocount = o >= 0 ? r->ext[o].count : LR_CNT_ONCE;
    int stmt = s < r->n && r->at[s] >= 0 ? lr_ext_stmt(r, r->at[s]) : 0;
    if (ocount == LR_CNT_ZERO || ofrom == LR_NEVER || stmt == LR_NEVER) continue;   /* (a call no run reaches) */
    const LrStmt *st = lr_stmt_of(r, s);
    int sf = stmt > ofrom ? stmt : ofrom, loop = 0;
    for (int p = s < n ? par[s] : -1; st && p >= 0 && p < n && p != st->node; p = par[p])
      loop |= nt_kind(nt, p) == NK_WhileNode || nt_kind(nt, p) == NK_UntilNode || nt_kind(nt, p) == NK_ForNode;
    once &= ocount == LR_CNT_ONCE && st && !loop && !lr_stmt_repeats(r, nt, (LoadPoint){ st->region, (int)(st - r->st), s });
    runs++;
    if (sf < from) from = sf;
  }
  LrExt *e = &r->ext[i];
  e->from = !runs ? LR_NEVER : from > e->from ? from : e->from;
  e->count = !runs ? LR_CNT_ZERO : runs == 1 && once && !e->redo ? LR_CNT_ONCE : LR_CNT_MANY;   /* (a redo runs the body again) */
}
/* The extent of entry i (LrExt): from, sure and count of every body but a def's
   (lr_rta's), from the body around it, the statement that makes it and, for a
   block, its call. */
static void lr_ext_time(Compiler *c, const int *par, int n, int i) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (r->ext[i].timed) return;
  r->ext[i].timed = 1;
  int node = r->ext[i].node, body = r->ext[i].body, o = lr_ext_around(r, nt, par, n, node), dm = r->ext[i].dm, urun = r->ext[i].from;
  if (o >= 0) lr_ext_time(c, par, n, o);
  int ofrom = o >= 0 ? r->ext[o].from : 0, ocount = o >= 0 ? r->ext[o].count : LR_CNT_ONCE;
  int call = body == LR_B_BLOCK && node < n ? par[node] : node;
  int stmt = call >= 0 && call < r->n && r->at[call] >= 0 ? lr_ext_stmt(r, r->at[call]) : 0;
  const LrStmt *st = lr_stmt_of(r, call);
  int again = st && lr_stmt_repeats(r, nt, (LoadPoint){ st->region, (int)(st - r->st), call });
  LrExt *e = &r->ext[i];
  if (body == LR_B_DEF) return;
  e->from = ocount == LR_CNT_ZERO ? LR_NEVER : stmt > ofrom ? stmt : ofrom;   /* (a body in one that runs no time never runs) */
  if (dm) e->from = urun == LR_NEVER || e->from == LR_NEVER ? LR_NEVER : urun > e->from ? urun : e->from;   /* (a define_method body: from the first call of its method, lr_rta's) */
  e->count = e->from == LR_NEVER ? LR_CNT_ZERO : LR_CNT_MANY;
  if (dm) return;
  if (e->from != LR_NEVER && (body == LR_B_LAMBDA || (body == LR_B_BLOCK && e->cb && lr_proc_made(c, call) && !lr_named(c, nt_str(nt, call, "name"))))) {   /* (a lambda or proc of the program's own may run the block at once) */
    lr_closure_time(c, par, n, i, body == LR_B_LAMBDA ? node : call);
    return;
  }
  int end = body == LR_B_END || (body == LR_B_BLOCK && e->cb && lr_handler_call(c, call));
  if (end) {   /* registered where it stands, run when the program exits */
    e->from = e->from == LR_NEVER ? LR_NEVER : LR_POST;
    e->count = e->from == LR_NEVER ? LR_CNT_ZERO : !e->redo && (body == LR_B_END || (!again && ocount == LR_CNT_ONCE && st)) ? LR_CNT_ONCE : LR_CNT_MANY;
  }
  else if (body == LR_B_BLOCK && e->inplace && e->from != LR_NEVER) {
    int sure, cnt = lr_block_count(c, call, e->runs == ELAB_BLK_NOW, &sure);
    e->count = cnt == LR_CNT_ZERO || ocount == LR_CNT_ZERO ? LR_CNT_ZERO : cnt == LR_CNT_ONCE && ocount == LR_CNT_ONCE && !again && !e->redo ? LR_CNT_ONCE : LR_CNT_MANY;   /* (a redo runs the body again at the same step) */
    if (e->count == LR_CNT_ZERO) e->from = LR_NEVER;
    if (sure && o < 0 && st && st->region == 0 && !st->may && !st->partial && !st->kept && !nt_safe_nav(nt, call) && lr_runs_with_stmt(c, call)) e->sure = stmt;
  }
  else if (body == LR_B_REGION) e->count = e->from == LR_NEVER ? LR_CNT_ZERO : LR_CNT_ONCE;   /* (a load at no point: from its entry, lr_region_time) */
}
/* The first statement require `load` surely runs on (LrExt.sure), with the
   call that runs it there in *bind: its own, where it runs whenever that
   statement does (lr_runs_with_stmt) and the statement surely runs; that of
   the def or the block around it (o, its extent entry), where it runs
   whenever that body does (lr_runs_with_body) and the body surely runs
   (lr_rta_bind; an in-place block's row, lr_ext_time); LR_NEVER otherwise.
   A block is sure at its call's statement, and the code nested in that
   statement may run before the require does: the file is sure only past
   the statement's last point, with no one run. A require of a set of files
   (set) is sure for each only where the set is one file per word of the
   `each` or `each_with_index` block over a literal Array of Strings it
   stands in directly (prog_load_per_word: not a
   set a path pattern names), so it runs every one of them where that
   block, sure and the outermost body (a block with a body around it is
   never sure), runs for every word: one with no break, next, throw or
   other early exit anywhere in it (lr_jumps) */
static int lr_load_sure(Compiler *c, const int *par, int n, int load, int o, int set, int *bind) {
  LoadRecord *r = c->lrec;
  const LrStmt *q = lr_stmt_of(r, load);
  *bind = set ? -1 : load;
  if (o < 0)
    return !set && q && q->region == 0 && lr_stmt_applied(q, 0, q->may) == 1 && !q->partial && !q->kept && lr_runs_with_stmt(c, load) ? (int)(q - r->st) : LR_NEVER;
  if (set && !prog_load_per_word(c->nt, load)) return LR_NEVER;
  const LrExt *e = &r->ext[o];
  *bind = e->body == LR_B_DEF && !set ? e->bind : -1;
  if ((e->body != LR_B_DEF || set) && (e->body != LR_B_BLOCK || (set && lr_jumps(c->nt, e->node)))) return LR_NEVER;
  if (!lr_runs_with_body(c->nt, par, n, load, e->node)) return LR_NEVER;
  return e->body == LR_B_DEF ? e->sure : e->sure >= 0 && e->sure < r->nst ? r->st[e->sure].last : LR_NEVER;
}
/* Each region's extent from the loads that may run its file, after every
   other body's (lr_ext_time): from the first statement one of them may run
   on, past the body around it, and no earlier than the region's entry
   (lr_rta's rentry); never, where none may run. A require of a set of files
   (open, or of candidates) may load any of them, and a file an autoload
   names is loaded where the constant is first reached: such a file keeps
   its entry. sure from the first statement a require of the file, alone or
   in a set it runs every file of, surely runs on (lr_load_sure), and its bind where no other load (nor
   an autoload) may run the file: a require runs a file once, whatever other requires of it run
   before or after; not for a file a `load` may run again. One pass over the
   loads. */
typedef struct LrRegionAcc { int from, sure, bind, n; unsigned char loose, again; } LrRegionAcc;
static void lr_region_load(LrRegionAcc *a, int from, int sure, int bind, int again) {
  a->n++;
  a->again |= (unsigned char)again;
  if (from < a->from) a->from = from;
  if (sure < a->sure) a->sure = sure, a->bind = bind;
}
static void lr_region_time(Compiler *c, const int *par, int n) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  int nr = nt_nroots(nt);
  LrRegionAcc *a = sp_xmalloc(sizeof *a * (size_t)(nr + 1));
  LrRegionAcc *any = &a[nr];   /* (any: an open require's, of every file) */
  for (int f = 0; f <= nr; f++) a[f] = (LrRegionAcc){ LR_NEVER, LR_NEVER, -1, 0, 0, 0 };
  for (int k = 0; k < c->nautoloads; k++) if (c->autoloads[k].file > 0 && c->autoloads[k].file < nr) a[c->autoloads[k].file].loose = 1;
  NT_FOREACH_KIND(nt, NK_LoadNode, l) {
    int tf = (int)nt_int(nt, l, "target_file", -1), nc = prog_load_ncand(nt, l), open = prog_load_open(nt, l);
    if (l >= n || (!open && !nc && (tf <= 0 || tf >= nr))) continue;
    int o = lr_ext_around(r, nt, par, n, l), ofrom = o >= 0 ? r->ext[o].from : 0, ocount = o >= 0 ? r->ext[o].count : LR_CNT_ONCE;
    int stmt = l < r->n && r->at[l] >= 0 ? lr_ext_stmt(r, r->at[l]) : 0, bind = -1, again = is_load_name(nt_str(nt, l, "method"));
    if (ocount == LR_CNT_ZERO || ofrom == LR_NEVER || stmt == LR_NEVER) continue;   /* (a load no run reaches) */
    int from = stmt > ofrom ? stmt : ofrom, sure = open ? LR_NEVER : lr_load_sure(c, par, n, l, o, nc > 1, &bind);
    if (open) lr_region_load(any, from, LR_NEVER, -1, again);
    for (int k = 0; !open && k < (nc ? nc : 1); k++) {
      int f = nc ? prog_load_cand(nt, l, k) : tf;
      if (f > 0 && f < nr) lr_region_load(&a[f], from, sure, bind, again);
    }
  }
  for (int f = 1; f < nr; f++) {
    int root = nt_root(nt, f), from = a[f].from < any->from ? a[f].from : any->from;
    LrExt *e = root >= 0 && root < r->cextix && r->extix[root] ? &r->ext[r->extix[root] - 1] : NULL;
    if (!e || e->body != LR_B_REGION || e->from == LR_NEVER) continue;
    if (!a[f].loose) e->from = from == LR_NEVER ? LR_NEVER : from > e->from ? from : e->from;
    e->count = e->from == LR_NEVER ? LR_CNT_ZERO : a[f].again || any->again ? LR_CNT_MANY : LR_CNT_ONCE;
    if (e->count == LR_CNT_ONCE && a[f].sure != LR_NEVER && a[f].sure >= e->from) e->sure = a[f].sure, e->bind = a[f].n + any->n == 1 && !a[f].loose ? a[f].bind : -1;
  }
  free(a);
}
/* Every body's extent, made after lr_rta, one pass over the nodes: an entry for
   each body (a def's came with lr_rta) and the file root of each region, then
   its extent. */
static void lr_extents(Compiler *c) {
  LoadRecord *r = c->lrec;
  int n;
  const int *par = elab_node_parents(c, &n);
  for (int id = 0; id < n; id++) lr_ext_of(c, par, n, id);
  NT_FOREACH_KIND(c->nt, NK_RedoNode, id) {   /* a redo restarts the block, lambda (or loop) it stands in */
    for (int p = id < n ? par[id] : -1; p >= 0 && p < n; p = par[p]) {
      NodeKind k = nt_kind(c->nt, p);
      if (nt_is_block_kind(k)) { if (p < r->cextix && r->extix[p]) r->ext[r->extix[p] - 1].redo = 1; break; }
      if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode || k == NK_DefNode) break;
    }
  }
  for (int f = 1; f < nt_nroots(c->nt); f++) {
    int root = nt_root(c->nt, f);
    if (root >= 0 && root < n && r->at[root] >= 0 && r->st[r->at[root]].region > 0 && !(root < r->cextix && r->extix[root])) lr_ext_make(c, root, LR_B_REGION);
  }
  for (int i = 0; i < r->next; i++) lr_ext_time(c, par, n, i);
  if (r->nregion > 1) lr_region_time(c, par, n);
}

/* How many statements in seq [a, b) may run code of the program's */
static int lr_runs_in(const LoadRecord *r, int a, int b) {
  return (b < r->nst ? r->st[b].nrun : r->nrun) - (a < r->nst ? r->st[a].nrun : r->nrun);
}

/* the statements of region 0 that call one name outside a method body (sorted when asked), poison: a call of it
   stands in no statement of region 0 */
struct LrCallSt { int *st, n, cap; unsigned char poison, sorted; };
static int lr_int_cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
/* Take the calls of the nodes the record has grown by since the last scan (all of them the first time) into the per-name
   statement lists: a call a pass appended is read as an original one is. */
static void lr_calls_scan(Compiler *c, LoadRecord *r) {
  for (int id = r->cfirst_done; id < r->n; id++) {
    if (nt_kind(c->nt, id) != NK_CallNode) continue;
    int at = r->at[id];
    if (at >= 0 && (r->bits[id] & LR_LATE)) continue;   /* (a call in a method body or a kept block runs after code of the program's) */
    int st = at >= 0 && r->st[at].region == 0 ? at : -1;
    const char *nm[2];
    int n = call_node_names(c, id, nm);
    for (int q = 0; q < n; q++) {
      if (!nm[q]) continue;
      int k = anh_find(&r->cfirst, nm[q]);
      if (k < 0) {
        anh_add(&r->cfirst, nm[q]);
        k = r->cfirst.n - 1;
        r->cfirst_cs = sp_xrealloc(r->cfirst_cs,
                                   sizeof *r->cfirst_cs * (size_t)(k + 1));
        r->cfirst_cs[k] = (struct LrCallSt){ NULL, 0, 0, 0, 0 };
      }
      struct LrCallSt *cs = &r->cfirst_cs[k];
      cs->sorted = 0;
      if (st < 0) { cs->poison = 1; continue; }
      if (cs->n == cs->cap) {
        cs->cap = cs->cap ? 2 * cs->cap : 4;
        cs->st = sp_xrealloc(cs->st, sizeof(int) * (size_t)cs->cap);
      }
      cs->st[cs->n++] = st;
    }
  }
  r->cfirst_done = r->n;
}
unsigned long elab_hgen(Compiler *c) { return c->lrec ? c->lrec->hgen : 0; }

/* Can a call of `name` meet the attr_* call `node` before it has run, for an instance of class cls? An instance of a
   program's class exists only after the class is created (its first opening), so what runs before that matters not;
   a builtin class's instances exist from the program's start, so its interval starts there, whatever its reopenings. The accessor is made
   first when the attr_* statement is in region 0, on cls or a class above it (not a module a later include may
   bring), and from cls's creation to the attr_* statement (none, where the class is created after it) no statement
   runs code of the program's (lr_run_points) and no call of the name stands outside a method body (a call in a
   method body or a kept block runs after code of the program's). Then every call that can reach cls meets it,
   whatever its window. */
int elab_accessor_first(Compiler *c, int node, const char *name, int cls) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded || node < 0 || !name || cls < 0) return 0;
  int framed = elab_plan_enter(c, node), ok = 0;
  lr_run_points(c);
  r = c->lrec;
  int s = node < r->n ? r->at[node] : -1, body = node < c->nt->count ? c->node_cbody[node] : -1, nb = 0;
  const LrOpen *o = body >= 0 ? elab_class_bodies(c, cls, &nb) : NULL;
  if (s >= 0 && r->st[s].region == 0 && body >= 0 && !comp_class_is_module(c, &c->classes[body]) && (body == cls || is_descendant(c, cls, body)) && nb > 0) {
    int e = INT_MAX;   /* (the first opening of cls: the earliest statement of its headers; a builtin's instances exist from the start) */
    for (int i = 0; !c->classes[cls].is_builtin_const && i < nb; i++) {
      int h = o[i].node >= 0 && o[i].node < r->n ? r->at[o[i].node] : -1;
      if (h < 0 || r->st[h].region != 0) { e = -1; break; }
      if (h < e) e = h;
    }
    if (c->classes[cls].is_builtin_const) e = 0;
    ok = e >= 0 && (e >= s || lr_runs_in(r, e, s) == 0);
    if (ok && e < s) {
      lr_calls_scan(c, r);
      int k = anh_find(&r->cfirst, name);
      if (k >= 0) {
        struct LrCallSt *cs = &r->cfirst_cs[k];
        if (cs->poison) ok = 0;
        else {
          if (!cs->sorted) { qsort(cs->st, (size_t)cs->n, sizeof(int), lr_int_cmp); cs->sorted = 1; }
          int lo = 0, hi = cs->n;
          while (lo < hi) { int mid = (lo + hi) / 2; if (cs->st[mid] < e) lo = mid + 1; else hi = mid; }
          if (lo < cs->n && cs->st[lo] < s) ok = 0;   /* (a call of the name between the class's creation and the attr_*) */
        }
      }
    }
  }
  if (framed) elab_plan_leave(c);
  return ok;
}

/* The node the climb to a point goes on to from a: its parent; from a
   clone no file's root reaches (a method body a pass copied: a mixin's
   copy, a module_function's), the node it copies, where it stands as the
   call plan's frame stands it (lr_plan_place) */
static int lr_climb_up(Compiler *c, const int *par, int a) {
  if (par[a] >= 0) return par[a];
  /* a method a pass made for a node, which runs no earlier than it */
  int rf = nt_kind(c->nt, a) == NK_DefNode ? (int)nt_int(c->nt, a, "runs_from", 0) - 1 : -1;
  if (rf >= 0) return rf;
  int o = nt_clone_source(c->nt, a);
  return o >= 0 && o < a ? o : -1;
}

int elab_call_window(Compiler *c, int id, ElabWindow *w) {
  LoadRecord *r = elab_fresh(c);
  int np;
  const int *par = elab_node_parents(c, &np);
  int a = id;
  *w = (ElabWindow){ { -1, -1 }, { -1, -1 }, 0, 0, 0, 0 };
  while (a >= 0 && a < r->n && elab_point_of(c, a).region < 0) a = lr_climb_up(c, par, a);
  LoadPoint p = elab_point_of(c, a), end;
  if (!r->recorded || p.region < 0) return ELAB_UNKNOWN;
  lr_run_points(c);
  w->from = p;
  w->to = (LoadPoint){ p.region, r->rend[p.region] };
  if (a == id) {   /* its own statement, or the outermost body around it that runs again */
    NodeKind k = nt_kind(c->nt, r->st[p.seq].node);
    int e = nt_is_while_or_until_kind(k) ? p.seq : r->st[p.seq].rep;
    while (e >= 0 && r->st[e].rep >= 0) e = r->st[e].rep;
    w->from.seq = e >= 0 ? e : p.seq;
    w->to.seq = (e >= 0 ? r->st[e].last : p.seq) + 1;
    w->closed = 1;
    w->wraps = e >= 0;
    w->post = r->post && lr_ext_around(r, c->nt, par, np, id) >= 0;   /* (in a block or lambda, which may be kept and run after the load too) */
    return ELAB_YES;
  }
  const Scope *v = nt_kind(c->nt, a) == NK_DefNode ? comp_scope_of(c, id) : NULL;
  if (v && v->def_node == a && v->replaced && elab_body_def(c, id) == a &&
      elab_version_end(c, v->class_id, v->name, v->is_cmethod, a, &end) == ELAB_YES &&
      !elab_version_captured(c, v->name) && elab_runs_with(c, id, a)) {
    w->to = end;
    w->closed = 1;
  }
  /* (the collapse below keeps a window, not a proof; lr_rta walks the load
     only, and under --ext-entry the host calls into the program after it) */
  w->post = !w->closed && r->post;
  int run = lr_def_from(r, a);
  w->never = !g_ext_entries && nt_kind(c->nt, a) == NK_DefNode && run == LR_NEVER;
  if (nt_kind(c->nt, a) == NK_DefNode && run > w->from.seq)   /* nor before the body may first run (lr_rta) */
    w->from.seq = run < w->to.seq ? run : w->to.seq - 1;
  if (nt_kind(c->nt, a) == NK_DefNode && !lr_runs_in(r, w->from.seq, w->from.seq + 1)) {
    /* nor at a statement that runs no code of the program's (lr_run_points):
       from the first that may, w's last when none does */
    int lo = w->from.seq + 1, hi = w->to.seq;
    while (lo < hi) { int mid = lo + (hi - lo) / 2; if (lr_runs_in(r, w->from.seq, mid) > 0) hi = mid; else lo = mid + 1; }
    w->from.seq = lo - 1;
  }
  return ELAB_YES;
}

/* See analyze.h. The call's window starts where it may first run (elab_call_window: a method's body from the statement its
   first run reaches, past statements that run no code of the program's), so a def before that point is made before any run. */
int elab_def_before_call(Compiler *c, int id, int def) {
  ElabWindow w;
  if (def < 0 || elab_call_window(c, id, &w) != ELAB_YES) return 0;
  return elab_def_before_window(c, &w, def);
}
/* See analyze.h. */
int elab_def_before_window(Compiler *c, const ElabWindow *w, int def) {
  if (def < 0) return 0;
  LoadPoint d = elab_point_of(c, def);
  /* (and made for sure: not under a condition or in a block that may not run) */
  return d.region >= 0 && !elab_point_may(c, def) && !elab_point_partial(c, def) && elab_cmp(d, w->from) == PROG_BEFORE;
}

/* ...in a block the record takes to run at once, one whose typed call
   target keeps it (blk_kept), where the pass has marked it: a call there may
   be one a target keeps, before the typed pass has marked it */
int elab_in_kept_block(Compiler *c, int id) {
  return lr_in_body(c, comp_parent_map(c), c->nt->count, id, LRW_ASSUMED, 1);
}
/* Does node id run later than its point, at a time the syntax does not
   tell: in a block whose call the record answers ELAB_BLK_LATER for (a
   lazy chain's, placed at its call's point), or in an END body (placed at
   its statement), with no def or lambda between (a body of its own: its
   window is the def's)? It may then run any time after its point. */
int elab_runs_later(Compiler *c, int id) {
  int n;
  const int *par = elab_node_parents(c, &n);
  return lr_in_body(c, par, n, id, LRW_LATER, 0);
}
/* Does node id, which has a point of its own, run in a block the record keeps
   to run at a time the syntax does not tell (LrExt.kept: a Hash's default
   block, one a builtin or a method of the program's may keep)? It may run
   after any later statement of the load and from an exit handler, so a call
   there may meet versions its point does not hold: it is answered by its
   window. */
int elab_in_record_kept_block(Compiler *c, int id) {
  int n;
  const int *par = elab_node_parents(c, &n);
  lr_run_points(c);
  return lr_in_body(c, par, n, id, LRW_KEPT, 0);
}
int elab_in_unplaced_block(Compiler *c, int id) {
  int n;
  const int *par = elab_node_parents(c, &n);
  return lr_in_body(c, par, n, id, LRW_UNPLACED, 0);
}
void elab_window_open(Compiler *c, ElabWindow *w) {
  LoadRecord *r = elab_fresh(c);
  lr_run_points(c);
  w->to = (LoadPoint){ w->from.region, r->rend[w->from.region] };
  w->closed = 0;
}

/* The owners whose histories can be in cls's ancestry: its superclass chain
   and the modules mixed into any of those, a module's own mixins too (at any
   time, so a superset of lr_in_ancestry's). -1 when that is not known: a
   superclass or a mixin the record cannot resolve, code it cannot follow
   that may define (not one that only writes) run on one of them, or more
   owners than fit. A module's (mod) is itself and
   Object, whose constants its lookup reaches, and their mixins. */
static int lr_opaque_defines_nonbuiltin(Compiler *c, int k) {
  const LrHist *op = lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
  for (int j = 0; op && j < op->n; j++) {
    if (op->v[j].vis != LR_OPAQUE_DEFINES) continue;
    int node = op->v[j].node;
    const char *nm = node >= 0 && nt_kind(c->nt, node) == NK_CallNode ? nt_str(c->nt, node, "name") : NULL;
    if (nm && is_mixin_call(nm)) {
      int ac; const int *av = nt_call_args(c->nt, node, &ac);
      int ok = ac > 0;
      for (int q = 0; q < ac && ok; q++)
        ok = lr_is_unreopened_builtin_mod_ref(c, av[q]) || lr_class_ref_at(c, av[q], NULL) >= 0;
      if (ok) continue;
    }
    return 1;
  }
  return 0;
}

static int lr_ancestry_owners(Compiler *c, int cls, int *out, int cap, int mod) {
  LoadRecord *r = c->lrec;
  int n = 0, a = cls;
  for (int d = 0; a >= LR_MAIN; a = lr_super(c, a), d++) {
    if (d >= 64 || n >= cap) return -1;
    out[n++] = a;
  }
  if (mod && n == 1 && a == LR_UNKNOWN_CLASS && n < cap) out[n++] = LR_MAIN;
  if (a != LR_UNKNOWN_CLASS || out[n - 1] != LR_MAIN) return -1;
  for (int i = 0; i < n; i++) {
    if (lr_opaque_defines_nonbuiltin(c, out[i])) return -1;
    const LrClass *kc = lr_class(r, out[i]);
    for (int j = 0; kc && j < kc->nmix; j++) {
      int mod = lr_mixin_class(c, &kc->mix[j]), have = 0;
      if (mod < LR_MAIN) {   /* a builtin module has a history only if the program reopens it, which no name chain holds */
        if (!lr_builtin_mod_id(mod)) return -1;
        continue;
      }
      for (int k = 0; k < n && !have; k++) have = out[k] == mod;
      if (have) continue;
      if (n >= cap) return -1;
      out[n++] = mod;
    }
  }
  return n;
}

/* Does the statement holding node run for sure before p: placed, on no
   condition and in no body that may not run or be cut short, and ordered
   before p? */
static int lr_settled(Compiler *c, int node, LoadPoint p) {
  const LrStmt *s = node >= 0 ? lr_stmt_of(c->lrec, node) : NULL;
  return s && s->region >= 0 && !s->may && !s->partial && elab_cmp(elab_point_of(c, node), p) == PROG_BEFORE;
}

/* Is class k Object, Kernel or BasicObject, whose program methods and
   mixins no Class emitter lists among a class's inherited ones? */
static int lr_core_owner(Compiler *c, int k) {
  return k >= 0 && (k == comp_core_class(c, CORE_OBJECT) || k == comp_core_class(c, CORE_KERNEL) ||
                    k == comp_core_class(c, CORE_BASIC_OBJECT));
}

/* a call that sets or removes a constant or a class variable by name, or
   names a constant to autoload */
static int lr_setter_name(const char *n) {
  return is_const_set_name(n) || is_remove_const_name(n) || is_cvar_write_name(n) || is_autoload_name(n);
}

/* Is sc a scope a mixin made in its class: a copy of an include's or a
   prepend's method, the guard entry in front of a later one's copy
   (ENTRY_TABLE), or the hidden `= super` it stands in front of
   (Scope.super_behind)? It is the module's method, or none, and never
   one the class itself defines: Module#instance_methods(false) leaves
   it out */
static int lr_scope_mixed_in(const Scope *sc) {
  return sc->origin_module_ci || sc->is_include_copy || sc->is_prepend_copy || sc->super_behind || sc->entry == ENTRY_TABLE;
}

/* What of `kinds` the record's histories and the class and scope tables
   leave unsettled for a reflection on cls at p (owners: its ancestry,
   lr_ancestry_owners): every entry the record holds of them, and every
   contributor the tables hold -- an instance method's def, an alias, an
   attr the record has an entry of, a mixin (a scope a mixin made in cls
   is of the inherited kind: lr_scope_mixed_in). The inherited kind is
   unsettled too while main (a public top-level def), Object, Kernel or
   BasicObject holds any: the emitters do not list theirs. */
static unsigned lr_unsettled_tables(Compiler *c, int cls, const int *owners, int n, unsigned kinds, LoadPoint p) {
  LoadRecord *r = c->lrec;
  unsigned un = 0;
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (lr_key_memo(h->a)) continue;
    int own = h->a == cls ? 1 : 0, core = h->a == LR_MAIN || lr_core_owner(c, h->a);
    for (int o = 0; o < n && !own && h->a >= LR_MAIN; o++) own = owners[o] == h->a ? 2 : 0;
    int sg = h->a == LR_KEY_CONST && h->b <= 0;   /* (a singleton class body's, or an owner not known) */
    unsigned k = h->a == LR_KEY_CONST ? ELAB_GAIN_CONSTS : h->b || !own ? (h->b || !core ? 0 : ELAB_GAIN_INHERITED)
               : own == 1 ? ELAB_GAIN_METHODS : ELAB_GAIN_INHERITED;
    for (int j = 0; (kinds & k & ~un) && j < h->n; j++) {
      const LrDef *d = &h->v[j];
      /* a top-level def is Object's private method, which no listing of
         public and protected methods holds */
      if (h->a == LR_MAIN && d->kind <= LR_DEFINE_METHOD && d->vis == SP_VIS_PRIVATE) continue;
      if (core || sg || d->may || !lr_settled(c, d->node, p)) un |= k;
    }
  }
  for (int si = 0; (kinds & (ELAB_GAIN_METHODS | ELAB_GAIN_INHERITED) & ~un) && si < c->nscopes; si++) {
    const Scope *sc = &c->scopes[si];
    if (sc->class_id < 0 || sc->is_cmethod || !sc->name) continue;
    int core = lr_core_owner(c, sc->class_id), own = sc->class_id == cls ? (lr_scope_mixed_in(sc) ? 2 : 1) : 0;
    for (int o = 0; o < n && !own; o++) own = owners[o] == sc->class_id ? 2 : 0;
    if (core) un |= ELAB_GAIN_INHERITED;
    if (own && !lr_settled(c, sc->def_node, p)) un |= own == 1 ? ELAB_GAIN_METHODS : ELAB_GAIN_INHERITED;
  }
  const int cores[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT };
  for (int o = -3; o < n; o++) {   /* (the core classes first, then the owners) */
    int a = o < 0 ? comp_core_class(c, cores[o + 3]) : owners[o];
    if (o < 0 && a < 0) continue;
    const LrClass *kc = lr_class(r, a);
    for (int j = 0; kc && j < kc->nmix; j++)
      if (o < 0 || a == LR_MAIN || !lr_settled(c, kc->mix[j].node, p)) un |= kinds & ~ELAB_GAIN_METHODS;
    if (a < 0) continue;
    const ClassInfo *ki = &c->classes[a];
    unsigned k = a == cls ? ELAB_GAIN_METHODS : ELAB_GAIN_INHERITED;
    if (o < 0 && ki->naliases + ki->nreaders + ki->nwriters) un |= ELAB_GAIN_INHERITED;
    for (int j = 0; o >= 0 && (kinds & k & ~un) && j < ki->naliases; j++)
      if (!(ki->alias_sg && ki->alias_sg[j]) && !lr_settled(c, ki->alias_node[j], p)) un |= k;
    for (int j = 0; o >= 0 && (kinds & k & ~un) && j < ki->nreaders + ki->nwriters; j++) {
      char wn[256];
      snprintf(wn, sizeof wn, j < ki->nreaders ? "%s" : "%s=", j < ki->nreaders ? ki->readers[j] : ki->writers[j - ki->nreaders]);
      if (!lr_hist(r, a, 0, wn, 0)) un |= k;
    }
  }
  return un & kinds;
}

static int lr_owner_in(const int *owners, int n, int a) {
  for (int o = 0; o < n; o++) if (owners[o] == a) return 1;
  return 0;
}

/* Does a class_variable_set or remove_class_variable call, its receiver
   naming `on` (LR_UNKNOWN_CLASS: not known), set or remove one the emitters
   see: a class variable off cls's ancestry, one the owner it names holds
   itself (not one an ancestor overtook), or, on a receiver not known, one
   cls's ancestry holds? */
static int lr_cvar_set_seen(Compiler *c, int cls, const int *owners, int n, int call, int on) {
  int an; const int *av = nt_call_args(c->nt, call, &an);
  const char *nm = an ? vis_arg_name(c->nt, av[0]) : NULL;
  if (!nm) return 0;
  if (on >= 0 && !lr_owner_in(owners, n, on)) return 1;
  int k = comp_cvar_owner(c, on >= 0 ? on : cls, nm);
  return (on < 0 || k == on) && comp_cvar_index(&c->classes[k], nm) >= 0;
}

/* ...and what the nodes as they are leave unsettled: a class variable the
   tables hold with no write the record places in its class body itself;
   one name two owners' bodies write (which owner keeps it, or whether a
   read raises as overtaken, depends on the order of the writes); a call
   that sets or removes a class variable the tables do not hold; a call
   that sets or removes a constant by name on any receiver but cls, and an
   autoload; any of those calls the record cannot settle, call id aside */
static unsigned lr_unsettled_nodes(Compiler *c, int cls, const int *owners, int n, unsigned kinds, int id, LoadPoint p) {
  const NodeTable *nt = c->nt;
  unsigned un = 0;
  /* (the owners' body writes, sorted by name) */
  int nw = 0, cw = 0;
  LrCvarWrite *wr = NULL;
  for (int u = kinds & ELAB_GAIN_CVARS ? comp_kind_first(c, NK_ClassVariableWriteNode) : -1; u >= 0; u = comp_kind_next(c, u)) {
    int s = elab_self_value_at(c, u);
    const char *nm = nt_str(nt, u, "name");
    if (!nm || !lr_owner_in(owners, n, s)) continue;
    wr = lr_grow(wr, &cw, nw, sizeof *wr);
    wr[nw++] = (LrCvarWrite){ nm, u, s };
  }
  if (nw > 1) qsort(wr, (size_t)nw, sizeof *wr, lr_name_cmp);
  for (int o = 0; o < n; o++) {
    const ClassInfo *ki = owners[o] >= 0 ? &c->classes[owners[o]] : NULL;
    for (int j = 0; ki && (kinds & ELAB_GAIN_CVARS & ~un) && j < ki->ncvars; j++) {
      int k, body = 0;
      const LrCvarWrite *e = lr_name_range(wr, nw, sizeof *wr, ki->cvars[j], &k);
      for (int i = 0; i < k && !body; i++) body = e[i].owner == owners[o] && lr_settled(c, e[i].node, p);
      if (!body) un |= ELAB_GAIN_CVARS;
    }
  }
  for (int x = 1; x < nw && !(un & ELAB_GAIN_CVARS); x++)
    if (lr_name_cmp(&wr[x], &wr[x - 1]) == 0 && wr[x].owner != wr[x - 1].owner) un |= ELAB_GAIN_CVARS;
  free(wr);
  int *calls = NULL, nc = kinds & (ELAB_GAIN_CONSTS | ELAB_GAIN_CVARS) & ~un ? an_calls_named_if(c, lr_setter_name, nt->count, &calls) : 0;
  for (int i = 0; i < nc; i++) {
    const char *cn = nt_str(nt, calls[i], "name");
    unsigned k = is_cvar_write_name(cn) ? ELAB_GAIN_CVARS : ELAB_GAIN_CONSTS;
    if (calls[i] == id) continue;
    int rv = nt_ref(nt, calls[i], "receiver");
    int on = rv < 0 || nt_kind(nt, rv) == NK_SelfNode ? elab_self_value_at(c, calls[i]) : lr_class_ref_at(c, rv, NULL);
    /* (what the emitters do not see: an autoload, a constant set or
       removed on another receiver than cls, a class variable the tables
       do not hold) */
    int seen = is_autoload_name(cn) ? 0 : k == ELAB_GAIN_CONSTS ? on == cls : lr_cvar_set_seen(c, cls, owners, n, calls[i], on);
    if (!seen || !lr_settled(c, calls[i], p)) un |= k;
  }
  free(calls);
  return un & kinds;
}

/* Both, for call id */
static unsigned lr_unsettled_of(Compiler *c, int cls, const int *owners, int n, unsigned kinds, int id, LoadPoint p) {
  unsigned un = lr_unsettled_tables(c, cls, owners, n, kinds, p);
  return un | lr_unsettled_nodes(c, cls, owners, n, kinds & ~un, id, p);
}

/* An open-addressed slot of the memo for (id, cls) asked from window
   start w: its own, or the empty one it goes in */
static int lr_unset_slot(const int *key, int cap, int id, int cls, LoadPoint w) {
  unsigned h = ((unsigned)id * 31u + (unsigned)cls * 7u + (unsigned)w.seq) & (unsigned)(cap - 1);
  while (key[4 * h] >= 0 && (key[4 * h] != id || key[4 * h + 1] != cls || key[4 * h + 2] != w.region || key[4 * h + 3] != w.seq))
    h = (h + 1) & (unsigned)(cap - 1);
  return (int)h;
}

/* lr_unsettled_of for call id from window start w, kept while nothing it
   reads can have moved: the histories, the mixins and the scope owners
   the record sets (LoadRecord.hgen), the scopes' classes and names (the
   frozen scope index's epoch, the scope count), the aliases and parents
   (comp_class_shape_gen), the attrs and class variables (comp_table_gen),
   the class count and the nodes' names, kinds and refs (the node table's
   version and edits) */
static unsigned lr_unset_kept(Compiler *c, int cls, const int *owners, int n, int id, LoadPoint w) {
  LoadRecord *r = c->lrec;
  const unsigned all = ELAB_GAIN_METHODS | ELAB_GAIN_INHERITED | ELAB_GAIN_CONSTS | ELAB_GAIN_CVARS;
  if (!comp_scope_index_is_frozen()) return lr_unsettled_of(c, cls, owners, n, all, id, w);
  struct LrUnset *m = &r->unset;
  int same = m->key && m->of.hgen == r->hgen && m->of.sgen == comp_scope_index_gen() && m->of.shape == comp_class_shape_gen() &&
             m->of.tgen == comp_table_gen && m->of.ncls == r->ncls && m->of.nscopes == c->nscopes && m->of.nclasses == c->nclasses &&
             m->of.nver == c->nt->version && m->of.nedits == c->nt->edits;
  if (!same || 2 * (m->n + 1) > m->cap) {   /* start afresh, twice as large when full */
    int cap = same ? 2 * m->cap : 256;
    free(m->key); free(m->un);
    m->key = sp_xmalloc(sizeof(int) * 4 * (size_t)cap);
    m->un = sp_xmalloc((size_t)cap);
    memset(m->key, -1, sizeof(int) * 4 * (size_t)cap);
    m->cap = cap; m->n = 0;
    m->of.hgen = r->hgen; m->of.sgen = comp_scope_index_gen(); m->of.shape = comp_class_shape_gen();
    m->of.tgen = comp_table_gen; m->of.ncls = r->ncls; m->of.nscopes = c->nscopes; m->of.nclasses = c->nclasses;
    m->of.nver = c->nt->version; m->of.nedits = c->nt->edits;
  }
  int h = lr_unset_slot(m->key, m->cap, id, cls, w);
  if (m->key[4 * h] < 0) {
    m->un[h] = (unsigned char)lr_unsettled_of(c, cls, owners, n, all, id, w);
    m->key[4 * h] = id; m->key[4 * h + 1] = cls; m->key[4 * h + 2] = w.region; m->key[4 * h + 3] = w.seq; m->n++;
  }
  return m->un[h];
}

unsigned elab_class_unsettled(Compiler *c, int cls, unsigned kinds, int id, int keep) {
  LoadRecord *r = elab_fresh(c);
  ElabWindow w;
  int owners[64], n;
  /* (a file the compiler did not read, an autoload's too, can give the class anything) */
  if (g_require_unread || !r->recorded || cls < 0 || cls >= c->nclasses || elab_call_window(c, id, &w) != ELAB_YES ||
      (n = lr_ancestry_owners(c, cls, owners, 64, comp_class_is_module(c, &c->classes[cls]))) < 0) return kinds;
  return keep && r->plan_depth ? lr_unset_kept(c, cls, owners, n, id, w.from) & kinds
                               : lr_unsettled_of(c, cls, owners, n, kinds, id, w.from);
}

typedef struct { int m, nh, any, *cp; } LrSpanAcc;
/* history h's versions inside the window (p0, p1), when it is one of cls's ancestors' */
static void lr_span_take(Compiler *c, const LrHist *h, int cls, int sg, LoadPoint p0, LoadPoint p1, int post, LrSpanAcc *s) {
  /* (a module's singleton is on its own singleton's chain alone: one that extends it takes its instance methods) */
  int msg = h->b && h->a != cls && h->a >= 0 && h->a < c->nclasses && comp_class_is_module(c, &c->classes[h->a]);
  if ((h->b != sg && !sg) || msg || !lr_in_ancestry(c, cls, sg, h->a, p1)) return;
  int had = s->m;
  for (int j = 0; j < h->n; j++) {
    const LrDef *v = &h->v[j];
    /* (a version a body makes that first runs after the load is in a window that reaches past it: LoadRecord.post) */
    int after = v->body && lr_version_order(c, NULL, v, p1, 0) == PROG_AFTER && !(post && lr_def_from(c->lrec, v->body) == LR_POST);
    if (!lr_is_version(v) || (v->body ? after : !lr_inside(c, v->node, p0, p1))) continue;
    LoadPoint q = elab_point_of(c, v->node);
    if (v->may || elab_cmp(p0, q) != PROG_BEFORE || elab_cmp(q, p1) != PROG_BEFORE) { s->any = 1; continue; }
    if (!(s->m & (s->m - 1))) s->cp = sp_xrealloc(s->cp, sizeof(int) * (size_t)(s->m ? 2 * s->m : 1));
    int k = s->m++;
    while (k > 0 && s->cp[k - 1] > q.seq) { s->cp[k] = s->cp[k - 1]; k--; }
    s->cp[k] = q.seq;
  }
  s->nh += s->m > had;
}

/* The first statement of region `region` from which a call may run on
   cls: on its class object (sg) from the header that opens it, on an
   instance from the first statement one may exist (lr_rta); -1 where the
   record cannot tell (a builtin class, one no header opens, one opened in
   another region). In a program of more regions only an instance's, in a
   call of region 0: the openings do not bound a class there (another
   region may open it first, a write in a kept block may make it), while
   lr_rta's first instance stands for every way one is made. */
static int lr_live_from(Compiler *c, int cls, int sg, int region) {
  LoadRecord *r = c->lrec;
  lr_run_points(c);
  const LrClass *kc = cls >= 0 && !c->classes[cls].is_builtin_const ? lr_class(r, cls) : NULL;
  if (r->nregion > 1) return region != 0 || sg || !kc || !kc->nopen ? -1 : r->rinst[cls + 1];
  LoadPoint b = kc && kc->nopen ? elab_point_of(c, kc->open[0].node) : (LoadPoint){ -1, -1 };
  /* (a builder's write with no block opens no body, but makes the class
     there: a header that reopens it later is not where it opens) */
  int d = kc ? c->classes[cls].def_node : -1;
  NodeKind dk = d >= 0 ? nt_kind(c->nt, d) : NK_NilNode;
  if (b.region >= 0 && (dk == NK_ConstantWriteNode || dk == NK_LocalVariableWriteNode || dk == NK_ConstantPathWriteNode)) {
    LoadPoint wp = elab_point_of(c, d);
    if (wp.region == b.region && wp.seq < b.seq) b = wp;
  }
  /* (a record builder's write, `S = Struct.new(:a) do ... end`, makes the
     class there and no object of it: one may exist from the next
     statement on, its block's first, unless making the class runs a hook
     of the program's, the superclass's inherited, which is given the class) */
  int inst = b.seq + (b.region >= 0 && class_def_record(c->nt, d) >= 0 && elab_point_of(c, d).seq == b.seq && !lr_class_hook(c, "inherited", 1));
  return b.region != region ? -1 : sg ? b.seq : r->rinst[cls + 1] < inst ? inst : r->rinst[cls + 1];
}
int elab_class_live_at(Compiler *c, int cls, int sg, LoadPoint p) {
  LoadRecord *r = elab_fresh(c);
  return !r->recorded || p.region < 0 || p.seq >= lr_live_from(c, cls, sg, p.region);
}
/* elab_method_span; *idle when no statement of w that may run code of the
   program's sees a version (the one version counts all the same); every:
   the version over each stretch of w, whatever runs there (a body's own
   statement, which runs wherever the body is called: lr_body_copy_scope) */
static int lr_span(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w, const LrDef **out, int cap, int *idle, int every) {
  LoadRecord *r = c->lrec;
  LoadPoint p0 = w->from, p1 = w->to;
  if (!r || !r->recorded || !name || cls < LR_MAIN || p0.region < 0 || elab_cmp(p0, p1) != PROG_BEFORE) return -1;
  /* no call on a class before it opens, nor on an instance of it before
     the first statement one may exist (lr_live_from); none in w: w's last
     statement. In a program of more regions, on a class object or in a
     region other than 0, from w's start: more versions, never fewer */
  int bl = lr_live_from(c, cls, sg, p0.region);
  if (bl >= p1.seq) bl = p1.seq - 1;
  if (!every && p0.seq < bl && bl < p1.seq) p0.seq = bl;
  int n = 0, obs0 = 0, owners[64], no = lr_ancestry_owners(c, cls, owners, 64, 0);
  LrSpanAcc acc = { 0, 0, 0, NULL };
  const LrVers *x = lr_vers(r, name);
  if (no >= 0) {   /* the histories of the ancestors alone, through the hash */
    for (int i = 0; i < no; i++)
      for (int side = 0; side <= (sg != 0); side++) {
        const LrHist *h = lr_hist(r, owners[i], side, name, 0);
        if (h) lr_span_take(c, h, cls, sg, p0, p1, w->post, &acc);
      }
  }
  else
    for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink) lr_span_take(c, &r->hist[i], cls, sg, p0, p1, w->post, &acc);
  int m = acc.m, nh = acc.nh, any = acc.any, *cp = acc.cp;
  /* in a body that runs again, the version at its end is live at its start
     on the next run: so with the changes of one history only; with more, or
     a version w may not run or the record cannot order, any version of the
     chain, while the chain itself holds still */
  if (lr_chain_moves(c, cls, sg, name, p0, p1)) { free(cp); return -1; }
  if (any || (w->wraps && nh > 1)) { free(cp); return ELAB_SPAN_ANY; }
  const LrDef **got = sp_xmalloc(sizeof *got * (size_t)(m + 1));
  if (idle) *idle = 1;
  for (int i = 0; i <= m; i++) {
    if (i && i < m && cp[i] == cp[i - 1]) continue;
    int lo = i ? cp[i - 1] : p0.seq, hi = i < m ? cp[i] : p1.seq;
    /* a change point's statement on both sides: a hook runs after it, its
       arguments before */
    int obs = lr_runs_in(r, lo, i < m ? hi + 1 : hi) > 0;
    if (idle && obs) *idle = 0;
    if (!i) obs0 = obs;
    if (!every && !(obs || !m || (i == m && (!w->closed || (w->wraps && obs0))))) continue;
    const LrDef *d = NULL;
    int o = lr_search(c, cls, sg, name, -1, (LoadPoint){ p0.region, hi }, w->wraps ? LR_ONCE : 0, 0, &d, 0);
    if (o == ELAB_UNKNOWN) { free(cp); free(got); return ELAB_SPAN_ANY; }
    if (o != ELAB_YES) d = NULL;
    int k = 0;
    while (k < n && got[k] != d) k++;
    if (k == n) got[n++] = d;
  }
  for (int k = 0; k < n && k < cap; k++) out[k] = got[k];
  free(cp); free(got);
  return n;
}

int elab_method_span(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w, const LrDef **out, int cap) {
  return lr_span(c, cls, name, sg, w, out, cap, NULL, 0);
}
int elab_span_may_lack(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w) {
  LoadRecord *r = c->lrec;
  LoadPoint p0 = w->from;
  if (!r || !r->recorded || !name || cls < LR_MAIN || p0.region < 0 || elab_cmp(p0, w->to) != PROG_BEFORE) return 0;
  int bl = lr_live_from(c, cls, sg, p0.region), unsure;   /* (from where a call may run on cls, as lr_span) */
  if (bl >= w->to.seq) bl = w->to.seq - 1;
  if (p0.seq < bl) p0.seq = bl;
  return lr_search_found(c, cls, sg, name, -1, p0, 0, 0, NULL, 0, &unsure) == ELAB_NO;
}
int elab_instance_span(Compiler *c, int cls, const char *name, const LrDef **out, int cap) {
  LoadRecord *r = elab_fresh(c);
  if (!r->recorded || r->nregion > 1) return -1;
  lr_run_points(c);
  ElabWindow w = { { 0, 0, -1 }, { 0, r->rend[0], -1 }, 0, 0, 0 };
  return lr_span(c, cls, name, 0, &w, out, cap, NULL, 0);
}
void elab_call_meet(Compiler *c, int id, int cls, const char *name, int sg, int how, ElabMeet *m, const LrDef **out, int cap) {
  LoadPoint p = elab_point_of(c, id);
  int after = how & 1;
  memset(m, 0, sizeof *m);
  m->at = p.region >= 0 && !after && !(how & ELAB_MEET_COPY) ? elab_method_at(c, cls, name, sg, p, &m->d) : ELAB_UNKNOWN;
  m->win = ELAB_NO;
  if (m->at != ELAB_UNKNOWN) return;
  m->n = elab_call_span(c, id, cls, name, sg, after, &m->w, out, cap);
  m->win = m->n == ELAB_SPAN_NO_WINDOW ? ELAB_UNKNOWN : ELAB_YES;
  if (m->win != ELAB_YES) m->n = 0;
  if ((how & ELAB_MEET_RECORD) && p.region >= 0 && !(how & ELAB_MEET_COPY)) {
    /* (the window cannot tell, or holds a def of the statement the call
       stands in: the class body applies its defs as the statement starts, so
       a cell would hold the last of them however early the block runs, where
       the version at the point is the one a block that runs during the
       statement meets) */
    LoadRecord *r = elab_fresh(c);
    int later = 0;
    for (int k = 0; m->n > 0 && k < m->n && k < cap; k++) {
      int e = out[k] && !out[k]->body && out[k]->node >= 0 && out[k]->node < r->n ? r->at[out[k]->node] : -1;
      later |= e >= 0 && r->st[e].region == p.region && r->st[e].top == r->st[p.seq].top;
    }
    if (m->n == -1 || later) {
      m->at = elab_method_at(c, cls, name, sg, p, &m->d);
      if (m->at != ELAB_UNKNOWN) { m->win = ELAB_NO; m->n = 0; }
    }
  }
}
int elab_call_span(Compiler *c, int id, int cls, const char *name, int sg, int open, ElabWindow *w, const LrDef **out, int cap) {
  ElabWindow own;
  if (!w) w = &own;
  if (elab_call_window(c, id, w) != ELAB_YES) return ELAB_SPAN_NO_WINDOW;
  if (open) elab_window_open(c, w);
  return lr_span(c, cls, name, sg, w, out, cap, NULL, 0);
}

/* ---- the readers of a version (elab_version_met) ----
   Who may meet a version on cls's singleton chain: each call of the name
   the map was made of, a send naming it (`C.send(:v)`), and each Method's
   maker naming it (`C.method(:v)`),
   whose self may be cls or a class under it. lr_readers files each once
   per walk by the classes its self may be, under the keys a question about
   cls looks up:
     - RD_UNDER at each ancestor of x: self is x, so a question about cls
       finds it where x is cls or a class under it;
     - RD_AT at x: self is x or a class under it, so a question about cls
       finds it, looking up cls's superclasses, where cls is under x too;
     - RD_ANY: self may be any class, or the record cannot say.
   Who self is: for a constant receiver, its class, and for self in a class
   body, that class (RD_UNDER). For a bare call or one on self in a def,
   where the def is written directly in a class or module body (or in a
   `class << self` there) on no receiver or self, with no block or lambda
   between the call and the def, the def's owner says:
     - a class method of K runs on K or a class under it (both, at K);
     - a module's own method runs on the module (RD_UNDER at it);
     - a module's instance method (a module function's too) runs on what
       the module is mixed into: on a class object, through a mixin's copy
       of the method in a class whose singleton chain holds the module or
       a class under one (both, at each holder: lr_holders_make), or any
       where Class, Module, Object, BasicObject or Kernel holds it. Such a
       reader is asked as the copy's call (ELAB_MEET_COPY), as the call
       plan asks it;
     - a class's instance method runs on a class object only where the
       class is Class, Module, Object or BasicObject (RD_ANY), else never.
   A Method made of the def's name or of an alias of it may run the body on
   any object (`instance_method(:f).bind_call(x)`), as may a maker or a
   send of one whose name the record cannot read: RD_ANY. A question about
   cls reads its RD_UNDER bucket, the RD_AT bucket of each of its
   superclasses and the RD_ANY one, not every call of the name. The
   instance side is not filed by class yet: there each reader is RD_ANY. */
enum { RD_UNDER, RD_AT, RD_ANY, RD_MAKER };

static void lr_reader_add(LoadRecord *r, const char *name, int node, int kind, int key, int sg, int copy) {
  unsigned b = lr_hash(key, kind * 2 + sg, name);
  r->rdr = lr_grow(r->rdr, &r->crdr, r->nrdr, sizeof *r->rdr);
  r->rdr[r->nrdr] = (struct LrReader){ name, node, key, r->rdr_head[b], (unsigned char)kind, (unsigned char)sg, (unsigned char)copy };
  r->rdr_head[b] = r->nrdr++;
}
/* ...a reader whose self is x (RD_UNDER at x's ancestors), or x or a class
   under it as well (at: RD_AT at x) */
static void lr_reader_under(Compiler *c, LoadRecord *r, const char *name, int node, int x, int at, int copy) {
  for (int a = x, d = 0; a >= LR_MAIN && d < lr_chain_bound(c); a = lr_super(c, a), d++) lr_reader_add(r, name, node, RD_UNDER, a, 1, copy);
  if (at) lr_reader_add(r, name, node, RD_AT, x, 1, copy);
}
static int lr_reader_has(LoadRecord *r, const char *name, int kind, int key, int sg) {
  for (int v = r->rdr_head[lr_hash(key, kind * 2 + sg, name)]; v >= 0; v = r->rdr[v].next)
    if (r->rdr[v].kind == kind && r->rdr[v].key == key && sp_streq(r->rdr[v].name, name)) return 1;
  return 0;
}

/* The modules on module m's own chain (m, the modules it includes or
   prepends, theirs), into out[0..cap); -1 where one is a module the record
   does not know, or past cap */
static int lr_module_closure(Compiler *c, int m, int *out, int cap) {
  int n = 0;
  if (cap < 1) return -1;
  out[n++] = m;
  for (int i = 0; i < n; i++) {
    LrClass *kc = lr_class(c->lrec, out[i]);
    for (int j = 0; kc && j < kc->nmix; j++) {
      if (elab_mix_on_singleton(kc->mix[j].kind)) continue;
      int mod = lr_mixin_class(c, &kc->mix[j]), have = 0;
      if (mod < LR_MAIN) return -1;
      for (int k = 0; k < n && !have; k++) have = out[k] == mod;
      if (have) continue;
      if (n >= cap) return -1;
      out[n++] = mod;
    }
  }
  return n;
}

/* Which classes' singleton chains may hold each module, made once per
   walk for lr_readers: a class or module holds m by a mixin of its own (an
   extend, a singleton prepend, an include in `class << self`) of m or of a
   module whose chain holds m (lr_module_closure); it may hold any (wild)
   where one is of a module the record does not know, or code it cannot
   follow that may define runs on it; and every class's chain holds m
   (every) where Class, Module, Object, BasicObject, main's (Object's) or
   Kernel does, or holds any where the program may run code the record has
   not seen or one of those holds a module it does not know (all). */
typedef struct { int *head, n, cap, *wild, nwild; struct { int who, next; } *by; unsigned char *every, all; } LrHolders;
static void lr_holders_make(Compiler *c, LrHolders *h) {
  LoadRecord *r = c->lrec;
  int mods[64], nk = r->ncls;
  memset(h, 0, sizeof *h);
  h->head = sp_xmalloc(sizeof(int) * (size_t)(nk > 0 ? nk : 1));
  h->every = sp_xcalloc((size_t)(nk > 0 ? nk : 1), 1);
  h->wild = sp_xmalloc(sizeof(int) * (size_t)(nk > 0 ? nk : 1));
  for (int i = 0; i < nk; i++) h->head[i] = -1;
  int core[6] = { comp_core_class(c, CORE_CLASS_REOPEN), lr_core(r, CORE_MODULE), lr_core(r, CORE_OBJECT), LR_MAIN,
                  lr_core(r, CORE_KERNEL), comp_core_class(c, CORE_BASIC_OBJECT) };
  h->all = (unsigned char)elab_runs_unseen(c);
  for (int i = 0; i < 6 && !h->all; i++) {
    if (core[i] < LR_MAIN) continue;
    int nm = lr_module_closure(c, core[i], mods, 64);
    h->all = nm < 0 || lr_opaque_defines(r, core[i]);
    for (int k = 0; k < nm; k++) if (mods[k] + 1 < nk) h->every[mods[k] + 1] = 1;
  }
  for (int e = LR_MAIN; e + 1 < nk; e++) {
    const LrClass *kc = lr_class(r, e);
    int wild = lr_opaque_defines(r, e);
    for (int j = 0; kc && j < kc->nmix && !wild; j++) {
      if (!elab_mix_on_singleton(kc->mix[j].kind)) continue;
      int mod = lr_mixin_class(c, &kc->mix[j]), nm = mod >= LR_MAIN ? lr_module_closure(c, mod, mods, 64) : -1;
      wild = nm < 0;
      for (int k = 0; k < nm && !wild; k++) {
        if (mods[k] + 1 >= nk) continue;
        h->by = lr_grow(h->by, &h->cap, h->n, sizeof *h->by);
        h->by[h->n].who = e; h->by[h->n].next = h->head[mods[k] + 1]; h->head[mods[k] + 1] = h->n++;
      }
    }
    if (wild) h->wild[h->nwild++] = e;
  }
}
static void lr_holders_free(LrHolders *h) {
  free(h->head); free(h->by); free(h->wild); free(h->every);
}

/* ...the reader at call id whose receiver is self and whose value the
   record does not hold, filed by its def's owner (see above) */
static void lr_reader_self(Compiler *c, LoadRecord *r, const LrHolders *hd, int id, const char *name) {
  const NodeTable *nt = c->nt;
  int np, def = -1, body = -1;
  const int *par = elab_node_parents(c, &np);
  for (int a = id < np ? par[id] : -1; a >= 0 && a < np && body < 0; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (nt_is_block_kind(k) || (k == NK_DefNode && def >= 0) ||
        (k == NK_SingletonClassNode && (def < 0 || nt_kind(nt, nt_ref(nt, a, "expression")) != NK_SelfNode))) {
      def = -1;
      break;
    }
    if (k == NK_DefNode) def = a;
    else if (nt_is_class_or_mod_kind(k)) body = a;
  }
  int dr = def >= 0 ? nt_ref(nt, def, "receiver") : -1;
  const Scope *sc = def >= 0 && body >= 0 && (dr < 0 || nt_kind(nt, dr) == NK_SelfNode) ? comp_scope_of(c, id) : NULL;
  int k = sc && sc->def_node == def ? sc->class_id : -1;
  /* a Method made of the def's name, or of an alias of it */
  const char *names[8] = { def >= 0 ? nt_str(nt, def, "name") : NULL };
  int nn = names[0] ? 1 : 0, made = 0;
  for (int i = 0; i < nn && !made; i++) {
    made = lr_reader_has(r, names[i], RD_MAKER, -3, 1);
    const LrVers *x = lr_vers(r, names[i]);
    for (int a = x ? x->alias : -1; a >= 0 && nn < 8; a = r->valias[a].next) {
      const char *an = r->hist[r->valias[a].hist].name;
      int have = 0;
      for (int j = 0; j < nn && !have; j++) have = sp_streq(names[j], an);
      if (!have) names[nn++] = an;
    }
    if (nn == 8) made = 1;
  }
  if (k < 0 || k >= c->nclasses || made) { lr_reader_add(r, name, id, RD_ANY, -2, 1, 0); return; }
  if (!comp_class_is_module(c, &c->classes[k])) {
    int core = k == comp_core_class(c, CORE_CLASS_REOPEN) || k == lr_core(r, CORE_MODULE) || k == lr_core(r, CORE_OBJECT) ||
               k == comp_core_class(c, CORE_BASIC_OBJECT);
    if (sc->is_cmethod) lr_reader_under(c, r, name, id, k, 1, 0);
    else if (core) lr_reader_add(r, name, id, RD_ANY, -2, 1, 0);
    return;
  }
  if (sc->is_cmethod) lr_reader_under(c, r, name, id, k, 0, 0);
  if (sc->is_cmethod && !sc->is_module_function) return;
  if (hd->all || k + 1 >= r->ncls || hd->every[k + 1]) { lr_reader_add(r, name, id, RD_ANY, -2, 1, 1); return; }
  for (int v = hd->head[k + 1]; v >= 0; v = hd->by[v].next) lr_reader_under(c, r, name, id, hd->by[v].who, 1, 1);
  for (int i = 0; i < hd->nwild; i++) lr_reader_under(c, r, name, id, hd->wild[i], 1, 1);
}

/* The readers' buckets, filed once per walk: a pass that asks while it
   copies method bodies (register_extends, under a hold) asks of the calls
   the program was read with, a mixin's copy's call as the call it copies,
   asked as a copy's (ELAB_MEET_COPY). */
static void lr_readers_from(Compiler *c, LoadRecord *r, int from);
static void lr_readers(Compiler *c, LoadRecord *r) {
  const NodeTable *nt = c->nt;
  if (r->rdr_head && r->rdr_of.n == r->n && r->rdr_of.ver == r->ver) return;
  /* (a held map placed the nodes appended since, lr_map's climb: the readers of those alone are filed, unless one
     of them is a maker or a send that takes a name no literal gives, which changes how every self read is filed) */
  if (r->rdr_head && r->rdr_of.ver == r->ver && r->rdr_of.n > 0 && r->rdr_of.n < r->n) {
    int widen = 0;
    for (int id = r->rdr_of.n; id < r->n && !widen; id++) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(nt, id, "name");
      if (nm && is_send_family(nm)) { const char *by = call_sent_name(nt, id, NULL); widen = !by || is_method_object_maker(by); }
      if (nm && is_method_object_maker(nm) && !method_sym_arg(c, id)) widen = 1;
    }
    if (!widen || r->rdr_anymaker) {
      int from = r->rdr_of.n;
      r->rdr_of.n = r->n;
      lr_readers_from(c, r, from);
      return;
    }
  }
  if (!r->rdr_head) r->rdr_head = sp_xmalloc(sizeof(int) * LR_BUCKETS);
  for (int b = 0; b < LR_BUCKETS; b++) r->rdr_head[b] = -1;
  r->nrdr = 0;
  r->rdr_of.n = r->n; r->rdr_of.ver = r->ver;
  r->rdr_anymaker = 0;
  lr_readers_from(c, r, 0);
}
/* ...the readers of the nodes from `from` on, the makers first */
static void lr_readers_from(Compiler *c, LoadRecord *r, int from) {
  const NodeTable *nt = c->nt;
  int anymaker = r->rdr_anymaker;
  /* the makers first, by the name they take: a def whose name one takes
     runs on any self */
  for (int id = from; id < r->n; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (nm && is_send_family(nm)) {
      const char *by = call_sent_name(nt, id, NULL);
      anymaker |= !by || is_method_object_maker(by);
    }
    if (!nm || !is_method_object_maker(nm)) continue;
    const char *sym = method_sym_arg(c, id);
    if (sym) lr_reader_add(r, sym, id, RD_MAKER, -3, 1, 0);
    else anymaker = 1;
  }
  r->rdr_anymaker = (unsigned char)anymaker;
  LrHolders hd;
  lr_holders_make(c, &hd);
  for (int id = from; id < r->n; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    /* (its name, and the one a Method's maker or a send of a literal name
       takes, as the call plan binds it) */
    const char *keys[2];
    int nk = call_node_names(c, id, keys);
    int recv = nt_ref(nt, id, "receiver");
    NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
    int k = nt_is_const_ref_kind(rk) ? lr_class_ref_at(c, recv, NULL)
          : rk == NK_SelfNode ? elab_self_value_at(c, id) : LR_UNKNOWN_CLASS;
    for (int i = 0; i < nk; i++) {
      if (!keys[i]) continue;
      lr_reader_add(r, keys[i], id, RD_ANY, -2, 0, 0);
      if (k >= 0) lr_reader_under(c, r, keys[i], id, k, 0, 0);
      else if (k == LR_MAIN) continue;   /* (main is no class) */
      else if (rk == NK_SelfNode && !anymaker) lr_reader_self(c, r, &hd, id, keys[i]);
      else lr_reader_add(r, keys[i], id, RD_ANY, -2, 1, 0);
    }
  }
  lr_holders_free(&hd);
}

/* ...call id's part of elab_version_met: does the call plan bind it to the
   version made at def node `def` on cls's chain, or to an entry that holds
   it, from the versions it may meet (elab_call_meet): the one at its
   point, the one over its window, or, over a chain that holds still from
   the window's start, any of several (an entry, ct_version_at); copy: as
   the call in a mixin's copy of its body. In a block the record takes to
   run at once, a call may be one its typed target keeps
   (elab_in_kept_block), which no pass has marked yet, and in a block given
   to a method of the program's, one the pass has marked kept: either is
   asked as running after its point as well. */
static int lr_meet_holds(Compiler *c, const ElabMeet *m, const LrDef **ds, int cap, int cls, int sg, const char *name, int def) {
  if (m->at == ELAB_YES) return m->d && m->d->node == def;
  if (m->at == ELAB_NO || m->win != ELAB_YES || (m->n < 1 && m->n != ELAB_SPAN_ANY)) return 0;
  if (m->n == 1) return ds[0] && ds[0]->node == def;
  if (!elab_chain_settled(c, cls, sg, name, m->w.from)) return 0;
  if (m->n == ELAB_SPAN_ANY || m->n > cap) return 1;
  for (int k = 0; k < m->n; k++) if (ds[k] && ds[k]->node == def) return 1;
  return 0;
}
static int lr_call_meets(Compiler *c, int id, int copy, int cls, int sg, const char *name, int def) {
  int np;
  const int *par = elab_node_parents(c, &np);
  int later = elab_runs_later(c, id), held = lr_in_body(c, par, np, id, LRW_ASSUMED, 0);
  /* (a call in a block the record keeps is asked over its window by the call plan, elab_call_meet's
     ELAB_MEET_RECORD, which leaves the version at its point where the window holds a def of its
     statement: the point's version and the window's together hold every version it may be bound to) */
  held |= !later && elab_in_record_kept_block(c, id);
  const LrDef *ds[16] = { NULL };
  ElabMeet m;
  elab_call_meet(c, id, cls, name, sg, later | (copy ? ELAB_MEET_COPY : 0), &m, ds, 16);
  if (lr_meet_holds(c, &m, ds, 16, cls, sg, name, def)) return 1;
  if (later || !held) return 0;
  elab_call_meet(c, id, cls, name, sg, 1 | (copy ? ELAB_MEET_COPY : 0), &m, ds, 16);
  return lr_meet_holds(c, &m, ds, 16, cls, sg, name, def);
}
/* ...one bucket's part */
static int lr_readers_meet(Compiler *c, LoadRecord *r, int kind, int key, int cls, int sg, const char *name, int def) {
  for (int v = r->rdr_head[lr_hash(key, kind * 2 + sg, name)]; v >= 0; v = r->rdr[v].next) {
    const struct LrReader *e = &r->rdr[v];
    if (e->kind == kind && e->key == key && e->sg == sg && sp_streq(e->name, name) && lr_call_meets(c, e->node, e->copy, cls, sg, name, def)) return 1;
  }
  return 0;
}
/* Does the call plan bind a call of `name`, or a Method's maker naming it,
   whose self may be cls or a class under it (lr_readers), to the version
   made at def node `def` on cls's chain (its singleton's when sg) or to an
   entry holding it, from the versions the call may meet (elab_call_meet,
   lr_call_meets)? */
int elab_version_called(Compiler *c, int cls, int sg, const char *name, int def) {
  LoadRecord *r = elab_fresh(c);
  if (!r->recorded || !name || def < 0 || cls < 0) return 0;
  sg = sg ? 1 : 0;
  lr_readers(c, r);
  /* the readers whose self is cls or a class under it, or a class cls is
     under, or any */
  int met = lr_readers_meet(c, r, RD_UNDER, cls, cls, sg, name, def);
  for (int a = cls, d = 0; sg && !met && a >= LR_MAIN && d < lr_chain_bound(c); a = lr_super(c, a), d++)
    met = lr_readers_meet(c, r, RD_AT, a, cls, sg, name, def);
  return met || lr_readers_meet(c, r, RD_ANY, -2, cls, sg, name, def);
}
/* Does the program reach that version: does a call reach it
   (elab_version_called), or does an alias of the name on cls or a class
   under it capture it where it is made? */
int elab_version_met(Compiler *c, int cls, int sg, const char *name, int def) {
  if (elab_version_called(c, cls, sg, name, def)) return 1;
  LoadRecord *r = elab_fresh(c);
  if (!r->recorded || !name || def < 0 || cls < 0) return 0;
  sg = sg ? 1 : 0;
  const LrVers *x = lr_vers(r, name);
  int met = 0;
  for (int a = x ? x->alias : -1; a >= 0 && !met; a = r->valias[a].next) {
    const LrHist *h = &r->hist[r->valias[a].hist];
    const LrDef *d = NULL;
    LoadPoint p = elab_point_of(c, h->v[r->valias[a].j].node);
    met = h->b == sg && lr_under(c, h->a, cls) && p.region >= 0 &&
          elab_method_at(c, h->a, name, sg, p, &d) == ELAB_YES && d && d->node == def;
  }
  return met;
}

/* Can the program run code the record has not seen? Only through a load
   whose target it could not resolve: a require, require_relative, load or
   autoload the parse left in the tree as a call. A require or a load is
   Kernel's on no receiver or on Object or Kernel (`YAML.load` reads no
   file); an autoload on any receiver is one (`Mod.autoload(:X, path)`,
   which the parse leaves). The files of a closed set a computed path may
   name are seen: each is a region of its own. Read from the tree, once. */
int elab_runs_unseen(Compiler *c) {
  LoadRecord *r = lr_get(c);
  if (!r->unseen) {
    const NodeTable *nt = c->nt;
    int hit = 0, n = 0;
    const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
    for (int i = 0; !hit && i < n; i++) {
      int recv = nt_ref(nt, v[i], "receiver");
      const char *nm = nt_str(nt, v[i], "name");
      int nauto; comp_autoloads(c, v[i], &nauto);
      hit = !nauto && is_file_load_name(nm) &&
            (recv < 0 || is_autoload_name(nm) || (nt_kind(nt, recv) == NK_ConstantReadNode && is_object_root(nt_str(nt, recv, "name"))));
    }
    r->unseen = hit ? 2 : 1;
  }
  return r->unseen == 2;
}

/* May a version of `name` run outside its interval? Only the calls bound
   to it reach it while nothing else names the method: no Symbol or String
   in the program spells the name (an alias, a method object, a send, a
   respond_to?, an enum_for), the program names or makes no method by a
   name it computes (Compiler.names_by_value), and it runs no code the
   record has not seen (elab_runs_unseen). */
int elab_version_captured(Compiler *c, const char *name) {
  LrVers *x = c->lrec && c->lrec->recorded ? lr_vers(c->lrec, name) : NULL;
  if (!x) return 1;
  if (!x->captured) x->captured = c->names_by_value || elab_runs_unseen(c) || elab_name_spelled(c, name, -1, 0) ? 2 : 1;
  return x->captured == 2;
}
/* See analyze.h */
/* Is Symbol or String node one that runs no method it names: a node a rewrite made, or a presence query's
   argument (elab_name_spelled's runs)? */
static int elab_spelling_inert(Compiler *c, int node) {
  if (!an_written_call(c, node)) return 1;
  const int *par = comp_parent_map(c);
  int a = par[node], q = a >= 0 && nt_kind(c->nt, a) == NK_ArgumentsNode ? par[a] : -1;
  return q >= 0 && nt_kind(c->nt, q) == NK_CallNode && is_method_presence_name_query(nt_str(c->nt, q, "name"));
}
int elab_name_spelled(Compiler *c, const char *name, int except, int runs) {
  const NodeTable *nt = c->nt;
  int hit = 0, n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_SymbolNode, &n);
  for (int i = 0; !hit && i < n; i++) {
    const char *sv = nt_str(nt, v[i], "value");
    hit = v[i] != except && sv && sp_streq(sv, name) && !(runs && elab_spelling_inert(c, v[i]));
  }
  v = nt_nodes_of_kind(nt, NK_StringNode, &n);
  for (int i = 0; !hit && i < n; i++) {
    const char *s = nt_str(nt, v[i], "content");   /* a StringNode's text */
    hit = v[i] != except && s && sp_streq(s, name) && !(runs && elab_spelling_inert(c, v[i]));
  }
  return hit;
}

/* Did a pass make node, a copy included (nt_origin), or does it come from
   the builtin prelude (node_bi)? Such a node stands where the pass linked
   it, which for a def or a mixin a lowering appends, or a method body it
   copies into a helper, is after every file: no point in CRuby's load
   order the record holds. A library file's nodes are not among them: the
   load model places the file (a boot library at the program's start, any
   other at its require), and the record reads the point as it does for the
   program's own. Nor is a node a pass made to stand and run where its
   source stood (node_in_place: the source became the parentheses that run
   it, or a copy of it is one of the branches that do, every node of the copy
   marked), which stands where it is linked, in its frame, once; nor a node of
   an eval's text the graft put in place of the eval (node_eval), which runs
   where the eval runs, as the program's own code does. The marks decide, a
   clone or not: a copy that is not marked is unplaced. */
static int lr_unplaced(Compiler *c, int node) {
  char how = 0; int a = 0, k = 0; unsigned pass = 0;
  int made = nt_origin(c->nt, node, &how, &a, &pass, &k) >= 0;
  return nt_int(c->nt, node, "node_bi", 0) ||
         (made && !nt_pass_flag(c->nt, node, NT_PF_NODE_IN_PLACE) && !nt_int(c->nt, node, "node_eval", 0));
}

/* May what the record cannot order supply `name` on cls's chain (its
   singleton's when sg) at p: a version of the name a pass made, a mixin a
   pass made into a class on the chain, or code the record cannot follow
   (a send, an eval of a String) run on one before p, but code that only
   writes (LR_OPAQUE_WRITES)? */
static int lr_unplaced_def(const LrDef *v) { return v->kind <= LR_REMOVE && v->unplaced == 1 && !v->absent; }
/* ...does some history of x's name hold a version a pass made or a def in a body the record holds at no point:
   all that lr_unordered_supply's walk of the histories counts, asked once per name (memo supply), so that an ask
   on each class of a program does not walk every class's history */
static int lr_vers_unordered(Compiler *c, LrVers *x) {
  LoadRecord *r = c->lrec;
  for (int i = x->first; !x->supply && i >= 0; i = r->hist[i].nlink)
    for (int j = 0; j < r->hist[i].n; j++)
      if (lr_unplaced_def(&r->hist[i].v[j]) || (lr_is_version(&r->hist[i].v[j]) && lr_unplaced(c, r->hist[i].v[j].node))) x->supply = 2;
  if (!x->supply) x->supply = 1;
  return x->supply == 2;
}
static int lr_unordered_supply(Compiler *c, int cls, int sg, const char *name, LoadPoint p, int own) {
  LoadRecord *r = c->lrec;
  LrVers *x = own ? NULL : lr_vers(r, name);
  /* (a def of the name in a body the record holds at no point, a class body in a value or a builder's
     block, runs when that body does, which the record does not order against p: it counts where its class may
     be on cls's chain (cls, a superclass, a module mixed in: lr_in_ancestry), or is no class the record
     names, and where no def of the name the record places is on the chain, whose points the record orders
     the call by, as it does a version of the name a pass made) */
  int unpl = 0, placed = 0;
  for (int i = x && lr_vers_unordered(c, x) ? x->first : -1; i >= 0; i = r->hist[i].nlink) {
    int on = -1;
    for (int j = 0; j < r->hist[i].n; j++) {
      const LrDef *v = &r->hist[i].v[j];
      if (lr_is_version(v) && lr_unplaced(c, v->node)) return 1;
      if (!lr_unplaced_def(v) && !lr_is_version(v)) continue;
      if (on < 0) on = lr_chain_may_hold(c, cls, sg, r->hist[i].a, p);
      if (on && lr_unplaced_def(v)) unpl = 1;
      else if (on) placed = 1;
    }
  }
  const LrHist *oh = own ? lr_hist(r, cls, sg, name, 0) : NULL;
  for (int j = 0; oh && j < oh->n; j++) {
    if (lr_is_version(&oh->v[j]) && lr_unplaced(c, oh->v[j].node)) return 1;
    if (lr_unplaced_def(&oh->v[j])) unpl = 1;
    else if (lr_is_version(&oh->v[j])) placed = 1;
  }
  if (unpl && !placed) return 1;
  /* (an ask of cls's own history (own) can be supplied only on cls itself:
     what its ancestry mixes in is not its own, so the owners are not
     walked, which would make one ask per class read every class; any
     other, the classes that may be on cls's chain, lr_chain_reach, which
     are all where the record holds no answer: one ask per call that read
     every class made a program's calls quadratic in its classes) */
  int nc = 0;
  const struct LrAncK *ch = own ? NULL : lr_chain_reach(c, cls, sg, &nc);
  for (int i = 0; ch ? i < nc : own ? i < 1 : LR_MAIN + i + 1 < r->ncls; i++) {
    int k = ch ? ch[i].k : own ? cls : LR_MAIN + i;
    const LrClass *kc = lr_class(r, k);
    const LrHist *op = lr_hist(r, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
    if ((!kc || !kc->nmix) && !op) continue;
    if (!lr_chain_on(c, cls, sg, ch ? &ch[i] : NULL, k, p)) continue;
    for (int j = 0; kc && j < kc->nmix; j++)
      if (lr_unplaced(c, kc->mix[j].node)) return 1;
    for (int j = 0; op && j < op->n; j++)
      if (op->v[j].vis == LR_OPAQUE_DEFINES && elab_cmp(elab_point_of(c, op->v[j].node), p) != PROG_AFTER) return 1;
  }
  return 0;
}

/* Is cls a class a record builder's write makes (`Foo = Struct.new(:a)`,
   `k = Data.define(:a)`, made at the write: record_write_class)? Its
   superclass is the builtin Struct or Data, Object's subclass, whose
   methods the builtin tables answer; its own singleton answers new, [],
   members and inspect (is_record_class_cmethod). */
static int lr_record_class(Compiler *c, int cls) {
  int d = cls >= 0 && cls < c->nclasses ? c->classes[cls].def_node : -1;
  return class_def_record(c->nt, d) >= 0;
}

/* Does cls's chain pass a class whose superclass the record does not
   hold: one whose header names a superclass the record does not know (`<
   Struct.new(:a)`, a core class), a class with no header? Its ancestors
   past it are unknown. A record class's is the builtin Struct or Data,
   then Object (lr_record_class). */
static int lr_chain_open(Compiler *c, int cls) {
  for (int a = cls, d = 0; a >= 0 && a < c->nclasses; a = lr_super(c, a)) {
    if (++d > lr_chain_bound(c)) return 1;
    LrClass *k = lr_class(c->lrec, a);
    int dn = c->classes[a].def_node;
    if (k && k->has_sup) { if (lr_later(c, &k->sup, k->sup_ref) < 0) return 1; continue; }
    if (c->classes[a].parent >= 0 || class_def_is_module(c->nt, dn) || lr_record_class(c, a)) continue;
    if (!class_def_is_class(c->nt, dn) || class_def_super(c->nt, dn) >= 0) return 1;
  }
  return 0;
}
/* Is every instance cls's new makes a plain object: cls a class of the
   program whose chain, as the record knows it, reaches Object through
   classes of the program alone (not Module, Class or Struct), in a program
   that defines no method of new's name? */
static int lr_new_makes_object(Compiler *c, int cls, const char *new_name) {
  if (cls < 0 || lr_named(c, new_name) || lr_chain_open(c, cls)) return 0;
  for (int a = cls, g = 0; g < lr_chain_bound(c); g++, a = lr_super(c, a)) {
    if (a == LR_MAIN || (a >= 0 && a == comp_core_class(c, CORE_OBJECT))) return 1;
    if (!class_def_is_class(c->nt, a >= 0 && a < c->nclasses ? c->classes[a].def_node : -1)) return 0;
  }
  return 0;
}

/* Is node a value no module can be where it stands: a builtin's own
   constructor on the core class (`Object.new`, `Hash.new`), a program
   class's new whose instances are plain objects (lr_new_makes_object), or
   a constant whose write the record finds there is one? */
int elab_value_not_module(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const LrDef *d = NULL;
  NodeKind k = node >= 0 ? nt_kind(nt, node) : NK_NilNode;
  if (k == NK_ConstantReadNode && !lr_root_read(nt, node)) {
    if (lr_const_at(c, node, lr_written_name(nt, node), elab_point_of(c, node), &d, LR_KEY_CONST) != ELAB_YES ||
        nt_kind(nt, d->node) != NK_ConstantWriteNode) return 0;
    node = nt_ref(nt, d->node, "value");
    k = node >= 0 ? nt_kind(nt, node) : NK_NilNode;
  }
  int r = k == NK_CallNode && nt_ref(nt, node, "block") < 0 ? nt_ref(nt, node, "receiver") : -1;
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || lr_root_read(nt, r)) return 0;
  const char *cn = nt_str(nt, r, "name"), *mn = nt_str(nt, node, "name");
  if (is_value_constructor(cn, mn))
    return lr_const_at(c, r, cn, elab_point_of(c, r), &d, LR_KEY_CONST) == ELAB_NO;
  return is_new_name(mn) && lr_new_makes_object(c, lr_class_ref_at(c, r, NULL), mn);
}

/* The memo of elab_record_class_of, kept while what it reads holds: the
   histories (the record's superclasses), the parents (comp_class_shape_gen),
   the class count and the nodes' refs (the node table's version and edits),
   as lr_unset_kept's. NULL while the record is still being made, whose
   superclasses are not all set. */
static int *lr_rclass_memo(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r->recorded || r->rec) return NULL;
  if (!r->rclass || r->rclass_of.hgen != r->hgen || r->rclass_of.shape != comp_class_shape_gen() || r->rclass_of.nclasses != c->nclasses ||
      r->rclass_of.nver != c->nt->version || r->rclass_of.nedits != c->nt->edits) {
    free(r->rclass);
    r->rclass = sp_xcalloc((size_t)c->nclasses + 1, sizeof(int));
    r->rclass_of.hgen = r->hgen; r->rclass_of.shape = comp_class_shape_gen(); r->rclass_of.nclasses = c->nclasses;
    r->rclass_of.nver = c->nt->version; r->rclass_of.nedits = c->nt->edits;
  }
  return r->rclass;
}

/* The record class cls is or inherits from (-1 for none): a class of the
   program that is a Struct or Data builder's, or whose superclass is such
   a call. It is a fact of the class, kept per class, so asking it of every
   class down a chain walks the chain once: the walk goes up to the first
   class that answers or is kept, and keeps the answer for each class it
   passed. */
int elab_record_class_of(Compiler *c, int cls) {
  int *memo = lr_rclass_memo(c), ans = -1, a = cls, n = 0;
  for (; a >= 0 && a < c->nclasses && n < lr_chain_bound(c); a = lr_super(c, a), n++) {
    int d = c->classes[a].def_node;
    if (memo && memo[a]) { ans = memo[a] - 2; break; }
    if (lr_record_class(c, a) || (d >= 0 && class_def_is_record_call(c->nt, class_def_super(c->nt, d)))) { ans = a; if (memo) memo[a] = a + 2; break; }
  }
  for (int b = cls; memo && n-- > 0; b = lr_super(c, b)) memo[b] = ans + 2;
  return ans;
}

int elab_record_cmethod(Compiler *c, int cls, const char *name) {
  int a = elab_record_class_of(c, cls);
  if (a < 0) return 0;
  /* (a Data class by its record call, the write's or the superclass's: the
     walk asks before register_structs sets is_data, lr_late_make) */
  int d = c->classes[a].def_node, call = class_def_record(c->nt, d);
  return is_record_class_cmethod(name, class_def_record_is_data(c->nt, call >= 0 ? call : class_def_super(c->nt, d)));
}

/* The point call id runs at, for the two call questions below, where the
   record places it: 0 for none (no point, a statement kept to run later or
   unplaced, a chain through a class whose superclass it does not hold) */
static int lr_call_point(Compiler *c, int id, int cls, LoadPoint *p) {
  LoadRecord *r = elab_fresh(c);
  /* (the last ask kept, for the calls one site makes by many names: a respond_to? at a computed name asks every
     candidate of the program. Not while the record is made, whose statements are still added) */
  struct LrCallPt *k = &r->callpt;
  ElabStamp st = elab_stamp(c);
  int same = !r->walk && k->made && k->id == id && k->cls == cls && k->plan == (r->plan_depth != 0) && k->edits == c->nt->edits &&
             k->shape == comp_class_shape_gen() && k->hgen == r->hgen && elab_stamp_same(k->st, st);
  if (same) { *p = k->p; return k->ok; }
  *p = elab_point_of(c, id);
  int ok = p->region >= 0 && r->recorded && !r->st[p->seq].kept && !lr_unplaced(c, id) && !lr_chain_open(c, cls);
  if (!r->walk) *k = (struct LrCallPt){ .made = 1, .id = id, .cls = cls, .plan = r->plan_depth != 0, .edits = c->nt->edits,
                                         .shape = comp_class_shape_gen(), .hgen = r->hgen, .st = st, .p = *p, .ok = ok };
  return ok;
}
/* A class-side ask of the Class reopening that finds none on its
   singleton: the tables' side holds the reopening's class methods as its
   instance methods (its own and its modules'), which every class answers,
   so its instance side's answer at p; ELAB_NO for any other class */
static int lr_class_reopen_side(Compiler *c, int cls, int sg, const char *name, LoadPoint p) {
  return sg && cls >= 0 && cls == comp_core_class(c, CORE_CLASS_REOPEN) ? elab_method_at(c, cls, name, 0, p, NULL) : ELAB_NO;
}
/* Is a none at call id's point p its answer: no method_missing may answer
   it (mm), no code the record cannot follow or supply it cannot order may
   define it, and the call runs at p, not any time after it (an END body,
   a lazy chain's block: elab_runs_later), when a later def may be live */
static int lr_none_holds(Compiler *c, int id, int owner, int sg, const char *name, LoadPoint p, int mm, int own) {
  if (mm && (elab_method_versions(c, "method_missing") || elab_method_versions(c, "respond_to_missing?"))) return 0;
  return !elab_runs_unseen(c) && !lr_unordered_supply(c, owner, sg, name, p, own) && !elab_runs_later(c, id);
}

int elab_call_method(Compiler *c, int id, int cls, const char *name, int sg, int mm) {
  LoadPoint p;
  if (!lr_call_point(c, id, cls, &p)) return ELAB_UNKNOWN;
  LoadRecord *r = c->lrec;
  const LrDef *d = NULL;
  int o = elab_method_at(c, cls, name, sg, p, &d);
  /* an undef or a removal of an earlier definition: the call's answer is
     that undef's, not one of a method not defined yet */
  if (o == ELAB_NO && d) return ELAB_UNKNOWN;
  /* the tables' side holds main's top-level functions as its own methods
     and its singleton's, and the Class reopening's class methods as its
     instance methods (lr_class_reopen_side) */
  if (o == ELAB_NO && cls < 0 && !sg) o = elab_method_at(c, LR_MAIN, name, 1, p, NULL);
  if (o == ELAB_NO) o = lr_class_reopen_side(c, cls, sg, name, p);
  /* a class's singleton chain passes Object's and BasicObject's singletons
     before Class's instance methods */
  int d0 = cls >= 0 ? c->classes[cls].def_node : -1;
  for (int i = 0; o == ELAB_NO && sg && d0 >= 0 && !class_def_is_module(c->nt, d0) && i < 2; i++) {
    int k = lr_core(r, i ? CORE_BASIC_OBJECT : CORE_OBJECT);
    if (k >= 0 && k != cls) o = elab_method_at(c, k, name, 1, p, NULL);
  }
  /* an instance's chain passes Object's reopenings: a module they include */
  int ob = o == ELAB_NO && !sg ? lr_core(r, CORE_OBJECT) : -1;
  if (ob >= 0 && ob != cls) o = elab_method_at(c, ob, name, 0, p, NULL);
  if (o == ELAB_NO && !lr_none_holds(c, id, cls < 0 ? LR_MAIN : cls, sg, name, p, mm, 0)) return ELAB_UNKNOWN;
  return o;
}

int elab_call_own_method(Compiler *c, int id, int cls, const char *name, int sg, int mixins) {
  LoadPoint p;
  if (!name || !lr_call_point(c, id, cls, &p)) return ELAB_UNKNOWN;
  const LrDef *d = NULL;
  int unsure = 0, o = mixins ? lr_search_one(c, cls, sg, name, -1, p, 0, 0, &d, 0, &unsure, 0)
                             : lr_own(c, lr_hist(c->lrec, cls, sg, name, 0), NULL, p, 0, 0, &d);
  /* (an undef or a removal: that one's answer, as elab_call_method's; a
     mixin that may have run: no answer) */
  if (o == LR_STOP || (o == ELAB_NO && (d || unsure))) return ELAB_UNKNOWN;
  if (o == ELAB_NO) o = lr_class_reopen_side(c, cls, sg, name, p);
  if (o == ELAB_NO && !lr_none_holds(c, id, cls, sg, name, p, 1, !mixins)) return ELAB_UNKNOWN;
  return o;
}

int elab_self_at(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  LoadPoint p = elab_point_of(c, node);
  if (p.region < 0) return LR_UNKNOWN_CLASS;
  int f = r->st[p.seq].frame;
  if (f < 0) return LR_MAIN;
  /* a class or module body, or a class builder's block (made at its write) */
  int cls = class_def_opens_frame(c->nt, r->st[f].node) ? elab_header_class(c, r->st[f].node, NULL, NULL) : LR_UNKNOWN_CLASS;
  return cls >= 0 ? cls : LR_UNKNOWN_CLASS;
}

int elab_self_value_at(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  const LrStmt *s = lr_stmt_of(r, node);
  if (!s || s->region < 0 || s->frame < 0 || s->up != s->frame) return LR_UNKNOWN_CLASS;
  return elab_self_at(c, node);
}

/* Find the class object whose body runs this expression, including in a
   file that the record cannot place at a unique load point. A block with
   an unknown caller can run with a different self. */
static int lr_lambda_self(Compiler *c, int node, const int *parent) {
  const NodeTable *nt = c->nt;
  for (int p = parent[node]; p >= 0; node = p, p = parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if ((nt_is_class_or_mod_kind(k)) && class_def_body(nt, p) == node)
      return elab_header_class(c, p, NULL, NULL);
    if (k == NK_DefNode || k == NK_LambdaNode || k == NK_SingletonClassNode ||
        (k == NK_BlockNode && (parent[p] < 0 || elab_block_when(c, parent[p], 0) != ELAB_BLK_NOW)))
      return LR_UNKNOWN_CLASS;
  }
  return LR_MAIN;
}

int elab_builtin_lambda(Compiler *c, int call, const int *parent) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver"), cls;
  if (recv < 0) cls = lr_lambda_self(c, call, parent);
  else {
    NodeKind k = nt_kind(nt, recv);
    if ((!nt_is_const_ref_kind(k)) ||
        (k == NK_ConstantPathNode && nt_ref(nt, recv, "parent") >= 0) ||
        !is_kernel_module_name(lr_written_name(nt, recv)) || elab_source_values_const(c, "Kernel")) return 0;
    int core = -1;
    cls = lr_class_ref_at(c, recv, &core);
    if (core != CORE_KERNEL && (cls < 0 || cls != comp_core_class(c, CORE_KERNEL))) return 0;
  }
  if (recv < 0 && !lr_class(r, cls)) return 0;
  if (!lr_class(r, cls)) return 1;   /* Kernel with no reopening */

  LrShadowWalk x = { .c = c, .walk = 1, .name = "lambda" };
  x.modules = sp_xcalloc((size_t)r->ncls, sizeof *x.modules);
  /* Kernel's module function is on Kernel's singleton, ahead of Module's
     instance methods. A receiverless call can reach the whole chain. */
  int shadow = lr_shadow_chain(&x, cls, 0, recv >= 0);
  free(x.modules);
  return !shadow;
}

/* Does def node `def` use the block it is given anywhere in it: one of the
   uses lr_def_block reads (a yield, a read of its block parameter, a
   hand-on by `&`, `...` or a super that takes no block of its own), or a
   read of its frame by name (is_local_reflection:
   `binding.local_variable_get(:b)`)? Read from the tree alone, so the
   answer is the same while the record is made and after. */
static int lr_def_uses_block(const NodeTable *nt, int def) {
  int ps = nt_ref(nt, def, "parameters"), bp = ps >= 0 ? nt_ref(nt, ps, "block") : -1, n = 0, uses = 0;
  const char *bn = bp >= 0 ? nt_str(nt, bp, "name") : NULL;
  int *ids = nt_subtree_ids((NodeTable *)nt, &def, 1, &n);
  for (int i = 0; i < n && !uses; i++) {
    const char *nm = nt_str(nt, ids[i], "name");
    switch (nt_kind(nt, ids[i])) {
      case NK_YieldNode: case NK_ForwardingArgumentsNode: uses = 1; break;
      case NK_SuperNode: case NK_ForwardingSuperNode: uses = nt_ref(nt, ids[i], "block") < 0; break;
      case NK_BlockArgumentNode: uses = nt_ref(nt, ids[i], "expression") < 0; break;
      case NK_LocalVariableReadNode: uses = bn && nm && sp_streq(nm, bn); break;
      case NK_CallNode: uses = nm && is_local_reflection(nm); break;
      default: break;
    }
  }
  free(ids);
  return uses;
}

/* Does the program take a method named `name` away anywhere: an undef, an
   undef_method or a remove_method that names it, or one whose argument the
   tree does not spell? (One sent by name makes the record answer for any
   name: lr_names_take.) Read from the tree, as lr_def_uses_block is: one
   in a method body, which the record holds at no point, may have run
   before any call. */
static int lr_name_taken_away(const NodeTable *nt, const char *name) {
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    int n = 0;
    const int *v = nt_arr(nt, u, "names", &n);
    for (int i = 0; i < n; i++) {
      const char *s = vis_arg_name(nt, v[i]);
      if (!s || sp_streq(s, name)) return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *nm = nt_str(nt, k, "name");
    if (!is_undef_method_name(nm) && !is_remove_method_name(nm)) continue;
    int n; const int *v = nt_call_args(nt, k, &n);
    for (int i = 0; i < n; i++) {
      const char *s = vis_arg_name(nt, v[i]);
      if (!s || sp_streq(s, name)) return 1;
    }
  }
  return 0;
}

/* Does every method a call of `name` may run drop the block it is given:
   is each place the program defines the name a def (no attr, alias or
   define_method, and none by a name the record cannot read: lr_names_take)
   that uses no block (lr_def_uses_block), and does it take the name away
   nowhere (lr_name_taken_away), which would leave a call to
   method_missing? The defs no point of the record sees are among them: one
   in a method body, or in a block kept to run later, which may be the
   version live when the call runs. */
static int lr_name_drops_block(Compiler *c, const char *name) {
  const LoadRecord *r = c->lrec;
  int nn = 0, nd = 0;
  if (r->names_any || r->nanon) return 0;
  lr_name_range(r->names, r->nnames, sizeof *r->names, name, &nn);
  const LrSite *d = lr_name_range(r->defs, r->ndefs, sizeof *r->defs, name, &nd);
  if (!nd || nd < nn) return 0;
  for (int i = 0; i < nd; i++)
    if (lr_def_uses_block(c->nt, d[i].node)) return 0;
  return !lr_name_taken_away(c->nt, name);
}

/* See analyze.h. */
int elab_runs_again(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  LoadPoint p = elab_point_of(c, node);
  return p.region < 0 || lr_stmt_repeats(r, c->nt, p);
}
/* See analyze.h. */
int elab_runs_before(Compiler *c, int node, int at) {
  LoadPoint p = elab_point_of(c, at);
  return p.region < 0 || lr_runs_again(c, node, p);
}

int elab_block_never_runs(Compiler *c, int call, int cls) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  int rv = nm ? nt_ref(nt, call, "receiver") : -1, blk = nm ? nt_ref(nt, call, "block") : -1;
  if (!c->lrec || cls < 0 || !nm || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  /* a name the walk has a reading of (an iterator's, class_eval's, a
     define_method's: elab_block_when) keeps it: the emitted call may be
     the builtin's, as a `loop` is whatever the class defines */
  if (elab_block_when(c, call, 0) != ELAB_BLK_UNKNOWN) return 0;
  LoadPoint p = elab_point_of(c, call);
  const LrDef *d = NULL;
  /* (a builtin's reopening answers by class methods the record does not hold) */
  if (p.region < 0 || !lr_ready(c, p) || elab_self_at(c, call) != cls || lr_repeat_holds(c->lrec, nt, p, -1) ||
      is_builtin_class_name(c->classes[cls].name) || is_builtin_module_name(c->classes[cls].name)) return 0;
  return lr_sg_chain_find(c, cls, nm, p, &d, NULL) == ELAB_YES && d && d->kind == LR_DEF && lr_name_drops_block(c, nm);
}

/* ---- a module's singleton class (elab_singleton_made) ---- */
/* Which module a form makes the singleton class of: a class id, or */
enum { LR_SG_ANY = -1, LR_SG_NONE = -2, LR_SG_MAIN = -3 };   /* any module it may be; none (an instance, a class); main, as self */
static int lr_sg_at(Compiler *c, int node, int *sing);
static int lr_cvar_cref_at(Compiler *c, int node);
/* Is cls, whose methods a def or a define_method block becomes, a class a
   module may be an instance of: Object, BasicObject, Kernel, Module, the
   Class reopening, or a module mixed into one of them (or none known) */
static int lr_sg_core_host(Compiler *c, int cls) {
  int ks[5] = { comp_core_class(c, CORE_OBJECT), comp_core_class(c, CORE_BASIC_OBJECT), comp_core_class(c, CORE_KERNEL),
                comp_core_class(c, CORE_MODULE), comp_core_class(c, CORE_CLASS_REOPEN) };
  if (cls < 0) return 1;
  for (int i = 0; i < 5; i++) {
    if (ks[i] < 0) continue;
    if (ks[i] == cls) return 1;
    const ClassInfo *k = &c->classes[ks[i]];
    for (int j = 0; j < k->nincluded_mods; j++) if (k->included_mods[j] == cls) return 1;
  }
  return 0;
}
/* ...the self of the body of the method def node `def` makes (a def, or a
   define_method call whose block is the body): an instance of the class
   it defines on, which may be a module only where that is Object, Kernel,
   Module or the like (lr_sg_core_host), as for main's top-level defs,
   which are Object's; none for a singleton method, whose def made the
   singleton class (`def self.m`, a def in a `class << x` body or an
   instance_eval block: lr_sg_at's *sing) */
static int lr_sg_body_self(Compiler *c, int def) {
  int sing = 0;
  if (nt_kind(c->nt, def) == NK_DefNode && nt_ref(c->nt, def, "receiver") >= 0) return LR_SG_NONE;
  int s = lr_sg_at(c, def, &sing);
  return !sing && (s == LR_SG_MAIN || s == LR_SG_ANY || (s >= 0 && lr_sg_core_host(c, s))) ? LR_SG_ANY : LR_SG_NONE;
}
/* ...expression e at node at (-1 for self): self's (lr_sg_at; main is no
   module), a constant's class (lr_class_ref_at), none for a builtin class
   or module the program has no class of, and any module for any other
   value */
static int lr_sg_who(Compiler *c, int at, int e) {
  NodeKind k = e >= 0 ? nt_kind(c->nt, e) : NK_SelfNode;
  int sing, core, ci;
  if (k == NK_SelfNode) return (ci = lr_sg_at(c, at, &sing)) == LR_SG_MAIN ? LR_SG_NONE : ci;
  if (!nt_is_const_ref_kind(k)) return LR_SG_ANY;
  ci = lr_class_ref_at(c, e, &core);
  if (ci == LR_LATER) lr_later(c, &ci, e);
  return ci >= 0 ? ci : core >= 0 ? LR_SG_NONE : LR_SG_ANY;
}
/* The class body the analysis puts placed node in (node_cbody) where the
   walk does not open it as a frame, whose self the record's frame (self,
   elab_self_at) is not: a body in a value, as `module V; @x = 1; end
   rescue nil`; -1 otherwise */
static int lr_sg_unframed(Compiler *c, int node, int self) {
  int cb = holder_cbody(c, node);
  return cb >= 0 && (self >= 0 || self == LR_MAIN) && cb != self ? cb : -1;
}
/* ...self where node runs, and in *sing whether a def there makes a
   singleton method of it. A placed node's is the record's (elab_self_at:
   a class or module body's, a constant builder's block's, main's), or in
   a frame that names none, a `class << x` body's (a singleton class) or
   an eval form's receiver (lr_frame_call), on which an instance_eval's
   defs are singleton methods. A node run later (in a method body, a
   lambda, a block kept) runs on the receiver of the nearest eval form
   around it, in a define_method block or a def on that body's self
   (lr_sg_body_self), else on the self of the placed node around it that
   makes the closure. */
static int lr_sg_at(Compiler *c, int node, int *sing) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  const LrStmt *s = lr_stmt_of(r, node);
  *sing = 0;
  if (!s) {
    int n;
    const int *par = elab_node_parents(c, &n);
    for (int v = node, p; v >= 0 && v < n && (p = par[v]) >= 0 && p < n; v = p) {
      if (nt_kind(nt, p) == NK_DefNode) return lr_sg_body_self(c, p);
      int call = nt_kind(nt, p) == NK_BlockNode ? par[p] : -1;
      const char *nm = call >= 0 && call < n && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      if (nm && is_eval_exec_family(nm)) { *sing = is_instance_eval_family(nm); return lr_sg_who(c, call, nt_ref(nt, call, "receiver")); }
      if (nm && is_define_method_name(nm)) return lr_sg_body_self(c, call);
      if (nm && is_define_singleton_method_name(nm)) return LR_SG_NONE;
      if (lr_stmt_of(r, p)) return lr_sg_at(c, p, sing);
    }
    return LR_SG_ANY;
  }
  int self = elab_self_at(c, node), u = lr_sg_unframed(c, node, self), f = s->frame >= 0 ? r->st[s->frame].node : -1;
  if (u >= 0) return u;
  if (self >= 0) return self;
  if (self == LR_MAIN) return LR_SG_MAIN;
  if (f >= 0 && nt_kind(nt, f) == NK_SingletonClassNode) { *sing = 1; return LR_SG_NONE; }
  int call = f >= 0 ? lr_frame_call(nt, f) : -1;
  const char *nm = call >= 0 ? nt_str(nt, call, "name") : NULL;
  if (!nm || !is_eval_exec_family(nm)) return LR_SG_ANY;
  *sing = is_instance_eval_family(nm);
  return lr_sg_who(c, call, nt_ref(nt, call, "receiver"));
}
/* The writes that set a variable whatever it holds: `@x &&= v` and
   `@x += v` read it first, which raises or keeps it unset where no write
   made it before */
static int lr_ivar_write_kind(NodeKind k) {
  return k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableTargetNode;
}
static int lr_cvar_write_kind(NodeKind k) {
  return k == NK_ClassVariableWriteNode || k == NK_ClassVariableOrWriteNode || k == NK_ClassVariableTargetNode;
}
/* Is a call of `name` on module who the class-level ivar write a desugar
   made of an `@x = v` or an instance_variable_set (civ_ensure_accessor)? */
static int lr_civ_setter_call(Compiler *c, int who, const char *name) {
  int si = who >= 0 ? comp_cmethod_in_class(c, who, name) : -1;
  return si >= 0 && c->scopes[si].def_node >= 0 && nt_int(c->nt, c->scopes[si].def_node, "civ_accessor", 0) == 2;
}
static void lr_sgm_add(Compiler *c, int node, int who, int sure) {
  LoadRecord *r = c->lrec;
  if (who < LR_SG_ANY || (who >= 0 && !comp_class_is_module(c, &c->classes[who]))) return;
  SP_VEC_ENSURE(r->sgm, r->csgm, r->nsgm + 1, 16);
  r->sgm[r->nsgm++] = (struct LrSgMaker){ node, who, (unsigned char)sure };
}
/* The forms of the program that may make a module's singleton class, but
   for the singleton's own entries the histories hold: a maker call
   (is_singleton_class_maker), also through a send of its name, or a
   Method made of it (whose call may come any time: not sure); a send or a
   Method maker of a computed name (which may name another method: not
   sure); `class << x`; an instance variable
   write on a module; a class variable write in one; a def in an
   instance_eval block, the receiver's singleton method; and an eval of a
   String, which may do any of these on any module. Each with the module
   it makes it on (lr_sg_who) and whether it does whenever its node runs.
   With them, the modules a singleton class's chain may hold
   (elab_module_on_singleton_chain): the core hosts' (lr_sg_core_host),
   each extend's and singleton prepend's, and, for an include or a prepend
   into a receiver the record cannot hold as a class
   (`m.singleton_class.include(M)`), any. Made once per map. */
static void lr_sg_makers(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (r->sgm && r->sgm_of.recorded == r->recorded && r->sgm_of.ver == r->ver && r->sgm_of.nclasses == c->nclasses) return;
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  r->nsgm = 0;
  r->sgm_of.recorded = r->recorded; r->sgm_of.ver = r->ver; r->sgm_of.nclasses = c->nclasses;
  if (!r->sgm) r->sgm = sp_xmalloc(sizeof *r->sgm * (size_t)(r->csgm = 16));
  free(r->sgchain);
  r->sgchain = sp_xcalloc((size_t)c->nclasses + 1, 1);
  r->sgchain_any = 0;
  for (int k = 0; k < c->nclasses; k++) r->sgchain[k] = (unsigned char)lr_sg_core_host(c, k);
  for (int k = LR_MAIN; k + 1 < r->ncls; k++) {
    const LrClass *lc = lr_class(r, k);
    for (int i = 0; lc && i < lc->nmix; i++) {
      int mod = lc->mix[i].mod;
      if (lc->mix[i].kind != LR_EXTEND && lc->mix[i].kind != LR_SG_PREPEND) continue;
      if (mod >= 0 && mod < c->nclasses) r->sgchain[mod] = 1;
      else r->sgchain_any = 1;
    }
  }
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      int a = nt_ref(nt, id, "arguments"), an = 0, recv = nt_ref(nt, id, "receiver");
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (!nm) continue;
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_ProgramNode, rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
      if ((is_include_name(nm) || is_prepend_name(nm)) && rk != NK_ConstantReadNode && rk != NK_ConstantPathNode && rk != NK_SelfNode)
        r->sgchain_any = 1;
      if (id >= r->n) continue;   /* (appended since the map: a desugar's, not the program's) */
      const char *ln = an > 0 ? an_literal_name(nt, av[0]) : NULL;
      int lit = nt_is_str_or_sym_kind(ak), sure = 1;
      if (is_code_eval_name(nm) && an > 0) { lr_sgm_add(c, id, LR_SG_ANY, 0); continue; }
      int who = lr_sg_who(c, id, recv);
      if (!is_singleton_class_maker(nm, an)) {
        if (an > 0 && is_send_family(nm) && (!lit || is_singleton_class_maker(ln, an - 1))) sure = lit;
        else if (an > 0 && is_method_object_maker(nm) && (!lit || is_singleton_class_maker(ln, 1))) sure = 0;
        else if (!lr_civ_setter_call(c, who, nm)) continue;
      }
      lr_sgm_add(c, id, who, sure);
    }
    else if (id >= r->n) continue;
    else if (k == NK_SingletonClassNode) lr_sgm_add(c, id, lr_sg_who(c, id, nt_ref(nt, id, "expression")), 1);
    else if (lr_ivar_write_kind(k)) lr_sgm_add(c, id, lr_sg_who(c, id, -1), 1);
    else if (lr_cvar_write_kind(k)) {
      int u = lr_stmt_of(r, id) ? lr_sg_unframed(c, id, elab_self_at(c, id)) : -1, ci = u >= 0 ? u : lr_cvar_cref_at(c, id);
      lr_sgm_add(c, id, ci >= 0 ? ci : ci == LR_MAIN ? LR_SG_NONE : LR_SG_ANY, 1);
    }
    else if (k == NK_DefNode && nt_ref(nt, id, "receiver") < 0) {
      int sing, who = lr_sg_at(c, id, &sing);
      if (sing) lr_sgm_add(c, id, who, 1);
    }
  }
  mtab_leave(c);
}
/* When form node, which makes a module's singleton class whenever it runs
   (sure) or may, runs as of p: ELAB_YES surely before p, ELAB_NO surely
   not before it, ELAB_UNKNOWN. Surely: lr_runs_with_stmt, in a statement
   placed under no condition. */
static int lr_sg_when(Compiler *c, int node, int may, int sure, LoadPoint p) {
  LoadRecord *r = c->lrec;
  const LrStmt *s = lr_stmt_of(r, node);
  if (!s || s->region < 0 || lr_unplaced(c, node)) return ELAB_UNKNOWN;
  LoadPoint q = { s->region, (int)(s - r->st), node };
  int o = elab_cmp(q, p);
  if (o == PROG_AFTER) return lr_runs_again(c, node, p) ? ELAB_UNKNOWN : ELAB_NO;
  if (o != PROG_BEFORE || may || !sure || s->may || s->partial || s->kept) return ELAB_UNKNOWN;
  return lr_runs_with_stmt(c, node) ? ELAB_YES : ELAB_UNKNOWN;
}
int elab_module_on_singleton_chain(Compiler *c, int cls) {
  LoadRecord *r = elab_fresh(c);
  if (!r->recorded || cls < 0 || cls >= c->nclasses) return 1;
  lr_sg_makers(c);
  return r->sgchain_any || r->sgchain[cls];
}
/* (does history h hold a version made at node, or one that removes the method: an undef, a remove_method?) */
static int lr_hist_holds(const LrHist *h, int node) {
  for (int j = 0; j < h->n; j++)
    if (h->v[j].node == node || (node < 0 && (h->v[j].kind == LR_UNDEF || h->v[j].kind == LR_REMOVE))) return 1;
  return 0;
}
int elab_singleton_made(Compiler *c, int cls, int at, const char *own) {
  LoadRecord *r = elab_fresh(c);
  if (cls < 0 || cls >= c->nclasses) return ELAB_UNKNOWN;
  /* a builtin module CRuby boots with its singleton class made (Math's,
     Process's: their module functions) */
  int slot = c->classes[cls].core_slot;
  if (slot >= 0 && comp_core_class(c, slot) == cls && builtin_singleton_at_boot(slot)) return ELAB_YES;
  /* (a node with no point of its own, in a body: from the first statement it may run on, where a form surely run
     before makes it for every run, and a later one may run before a later run) */
  LoadPoint p = elab_point_of(c, at);
  ElabWindow win;
  int late = r->recorded && p.region < 0 && elab_call_window(c, at, &win) == ELAB_YES && !win.never;
  if (late) p = win.from;
  if (!r->recorded || p.region < 0 || elab_runs_unseen(c)) return ELAB_UNKNOWN;
  int o = ELAB_NO;
  /* (own's history, where none of its versions removes the method: its forms, and another name's made at one of
     them, `module_function :m, :n`, have not run where none of own's versions is live) */
  const LrHist *oh = NULL;
  for (int i = 0; own && !oh && i < r->nhist; i++)
    if (r->hist[i].a == cls && r->hist[i].b && sp_streq(r->hist[i].name, own) && !lr_hist_holds(&r->hist[i], -1)) oh = &r->hist[i];
  /* the singleton's own entries: its defs and accessors, a
     module_function's copies, define_singleton_method's */
  for (int i = 0; i < r->nhist && o != ELAB_YES; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a != cls || !h->b || h == oh) continue;
    for (int j = 0; j < h->n && o != ELAB_YES; j++) {
      const LrDef *v = &h->v[j];
      if ((v->node >= 0 && nt_int(c->nt, v->node, "civ_accessor", 0)) || (oh && lr_hist_holds(oh, v->node))) continue;   /* a class-level ivar's accessor: its calls are the forms; a form of own's */
      int w = v->unplaced || v->body ? ELAB_UNKNOWN : lr_sg_when(c, v->node, v->may, 1, p);
      if (w != ELAB_NO || late) o = w == ELAB_NO ? ELAB_UNKNOWN : w;
    }
  }
  lr_sg_makers(c);
  for (int i = 0; i < r->nsgm && o != ELAB_YES; i++) {
    const struct LrSgMaker *m = &r->sgm[i];
    if ((m->cls != cls && m->cls != LR_SG_ANY) || (oh && lr_hist_holds(oh, m->node))) continue;
    int w = lr_sg_when(c, m->node, 0, m->sure, p);
    if (w == ELAB_YES && m->cls == LR_SG_ANY) w = ELAB_UNKNOWN;
    if (w != ELAB_NO || late) o = w == ELAB_NO ? ELAB_UNKNOWN : w;
  }
  return o;
}

int elab_cref_at(Compiler *c, int node) {
  (void)elab_fresh(c);
  LoadPoint p = elab_point_of(c, node);
  return p.region < 0 ? LR_UNKNOWN_CLASS : lr_cref(c, p.seq);
}

/* A class variable's lookup (CRuby's cvar base) skips the singleton class
   bodies around it and the cref an eval form's block pushes; a builder's
   block pushes none, nor does the anonymous class header a builder's block
   was rewritten to (block_made_body). So: the innermost class or module body
   around the statement node runs from, which for a method body or a block
   run later is the statement that defines or makes it. A clone (a module's
   method copied into each class that includes it) looks up from where the
   node it copies was written, along a chain of up to 64 copies. */
static int lr_cvar_cref_at(Compiler *c, int node) {
  LoadRecord *r = elab_fresh(c);
  LoadPoint p = elab_point_from(c, node);
  for (int depth = 0; p.region < 0 && depth < 64; depth++) {
    node = nt_clone_source(c->nt, node);
    if (node < 0) return LR_UNKNOWN_CLASS;
    p = elab_point_from(c, node);
  }
  if (p.region < 0) return LR_UNKNOWN_CLASS;
  for (int f = r->st[p.seq].frame; f >= 0; f = r->st[f].frame) {
    int h = r->st[f].node;
    NodeKind k = nt_kind(c->nt, h);
    if ((nt_is_class_or_mod_kind(k)) && !nt_int(c->nt, h, "block_made_body", 0))
      return elab_header_class(c, h, NULL, NULL);
  }
  return LR_MAIN;
}
/* Asked once the record is made, as elab_class_ref_at is: in the call
   plan's frame, so that a node a pass (or a String mutator's emission)
   appended since answers at its source position, and the map is not
   rebuilt per ask. A node the frame cannot place answers not known. */
int elab_cvar_cref_at(Compiler *c, int node) {
  LoadRecord *r = lr_get(c);
  if (!r->recorded || r->walk || r->plan_depth) return lr_cvar_cref_at(c, node);
  int framed = elab_plan_enter(c, node), ci = LR_UNKNOWN_CLASS;
  if (framed) {
    ci = lr_cvar_cref_at(c, node);
    elab_plan_leave(c);
  }
  return ci;
}

int elab_mixed_at(Compiler *c, int cls, int sg, int mod, LoadPoint p) {
  if (!lr_ready(c, p) || mod < 0) return ELAB_UNKNOWN;
  return lr_search(c, cls, sg, NULL, mod, p, p.region < 0, 0, NULL, 0);
}

/* ELAB_YES when either is, else ELAB_UNKNOWN when either is, else ELAB_NO
   (an undef's LR_STOP: none) */
static int lr_either(int a, int b) {
  return a == ELAB_YES || b == ELAB_YES ? ELAB_YES : a == ELAB_UNKNOWN || b == ELAB_UNKNOWN ? ELAB_UNKNOWN : ELAB_NO;
}

/* Does the program define a method `name` anywhere (lr_names_take)? */
static int lr_named(Compiler *c, const char *name) {
  return c->lrec->names_any || c->lrec->nanon || lr_defines(c->lrec, name);
}

/* ...by that name itself */
static int lr_defines(const LoadRecord *r, const char *name) {
  return bsearch(&name, r->names, (size_t)r->nnames, sizeof *r->names, lr_name_cmp) != NULL;
}
int elab_names_method(Compiler *c, const char *name) {
  const LoadRecord *r = c->lrec;
  return !r || (!r->recorded && !r->walk) || lr_named(c, name);
}
/* A method the compiler makes for the program after the record took its
   names (a synthesized helper a rewritten call names, such as
   __enum_to_a, which calls the program's #each) joins the set, kept
   sorted. */
void elab_names_add(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !name || lr_named(c, name)) return;
  lr_name(r, name, "");
  char *d = r->names[r->nnames - 1];
  int i = r->nnames - 1;
  while (i > 0 && strcmp(r->names[i - 1], d) > 0) { r->names[i] = r->names[i - 1]; i--; }
  r->names[i] = d;
}

/* Is a method of the program's what a call of `name` on class cls (main
   for LR_MAIN) finds at p: along its singleton's ancestors, which end in
   Class's, Module's, Object's and Kernel's instance methods (main's top
   level's among them)? A class the record does not know: by name. */
static int lr_runs(Compiler *c, int cls, const char *name, LoadPoint p) {
  if (cls < LR_MAIN) return lr_named(c, name) ? ELAB_UNKNOWN : ELAB_NO;
  return lr_search(c, cls, 1, name, -1, p, 0, 0, NULL, 0);
}

/* Does definition form `nm` at node, on class cls (sg: in its singleton),
   run code of the program's: a method of the form's own name the call
   finds, or a hook the form fires (definition_form_hooks) on the class it
   receives, or for a mixin on the module? */
static int lr_form_answer(Compiler *c, int node, int cls, int sg) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, node, "name");
  int ac; const int *av = nt_call_args(nt, node, &ac);
  LoadPoint p = elab_point_of(c, node);
  const char *hook[2];
  int nh = ac ? definition_form_hooks(nm, sg, hook) : 0, mix = is_mixin_call(nm);
  int o = lr_runs(c, cls, nm, p);
  for (int i = 0; i < nh; i++)
    for (int j = 0; j < (mix ? ac : 1); j++)
      o = lr_either(o, lr_runs(c, mix ? lr_class_ref_at(c, av[j], NULL) : cls, hook[i], p));
  return o;
}
/* ...kept for elab_form_runs */
static void lr_form_runs(ElabRec *x, int node, int cls, int sg, int may) {
  lr_version(x->r, LR_KEY_RUNS, node, "", (LrDef){ node, LR_OPAQUE, (unsigned char)lr_form_answer(x->c, node, cls, sg), (unsigned char)may, 0, NULL });
  lr_settle_add(x->r, SET_RUNS, node, cls, sg, may, 0, NULL);
}

int elab_form_runs(Compiler *c, int node) {
  if (!c->lrec || (!c->lrec->recorded && !c->lrec->walk)) return ELAB_UNKNOWN;
  const LrHist *h = lr_hist(c->lrec, LR_KEY_RUNS, node, "", 0);
  if (h && h->n) return h->v[h->n - 1].vis == ELAB_NO ? ELAB_NO : h->v[h->n - 1].may ? ELAB_UNKNOWN : h->v[h->n - 1].vis;
  if (!c->lrec->recorded) return ELAB_UNKNOWN;   /* not recorded yet */
  /* a form the record did not see as a statement (`private attr_reader
     :x`): by name, kept for the next question */
  const char *nm = nt_str(c->nt, node, "name"), *hook[2];
  int o = nm && lr_named(c, nm);
  for (int sg = 0; sg < 2 && !o; sg++)
    for (int i = definition_form_hooks(nm, sg, hook) - 1; i >= 0 && !o; i--) o = lr_named(c, hook[i]);
  o = o ? ELAB_UNKNOWN : ELAB_NO;
  lr_version(c->lrec, LR_KEY_RUNS, node, "", (LrDef){ node, LR_OPAQUE, (unsigned char)o, 0, 0, NULL });
  return o;
}

int elab_written_before(Compiler *c, ElabVar kind, const char *name, LoadPoint p) {
  if (!lr_ready(c, p)) return ELAB_UNKNOWN;
  const LrHist *h = lr_hist(c->lrec, -2 - (int)kind, kind == ELAB_CONST ? lr_const_owner(LR_MAIN) : 0, name, 0);
  int unsure = 0;
  for (int i = 0; h && i < h->n; i++) {
    const LrDef *v = &h->v[i];
    int o = p.region < 0 ? (v->may || elab_point_of(c, v->node).region != 0 ? PROG_UNKNOWN : PROG_BEFORE)
                         : elab_cmp(elab_point_done(c, v->node), p);
    if (o == PROG_UNKNOWN) unsure = 1;
    else if (o == PROG_BEFORE && !v->nil) { if (!v->may) return ELAB_YES; unsure = 1; }
  }
  return unsure ? ELAB_UNKNOWN : ELAB_NO;
}

/* The flat slot written by a history entry, after qualified names have
   been lowered. Class headers do not assign a value slot. */
static const char *lr_const_slot_name(const NodeTable *nt, int node) {
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_or_mod_kind(k)) return NULL;
  if (k == NK_CallNode) {
    /* a const_set the load stage left a call (desugar_const_set_write):
       Object's sets the top-level slot; any other's slot is not known */
    int a = nt_ref(nt, node, "arguments"), n = 0, rv = nt_ref(nt, node, "receiver");
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &n) : NULL;
    return n && rv >= 0 && nt_kind(nt, rv) == NK_ConstantReadNode && is_object_base_name(nt_str(nt, rv, "name")) ?
      vis_arg_name(nt, av[0]) : NULL;
  }
  int target = nt_ref(nt, node, "target");
  int kn = target >= 0 ? target : node;
  return nt_const_key_or_name(nt, kn);   /* (const_key_at) */
}

/* A plain assignment is a statement directly in a file or class body,
   including a class builder's body and a multiple assignment's targets. */
static int lr_const_plain(Compiler *c, int node) {
  LoadRecord *r = c->lrec;
  LoadPoint p = elab_point_of(c, node);
  NodeKind k = nt_kind(c->nt, node);
  if (p.region < 0 || (k != NK_ConstantWriteNode && k != NK_ConstantPathWriteNode && k != NK_ConstantTargetNode)) return 0;
  const LrStmt *s = &r->st[p.seq];
  if (s->may || s->partial || (node != s->node && nt_kind(c->nt, s->node) != NK_MultiWriteNode)) return 0;
  for (;;) {
    if (s->depth != (s->frame >= 0 ? r->st[s->frame].depth + 1 : 0)) return 0;
    if (s->frame < 0) return 1;
    s = &r->st[s->frame];
  }
}

static LrSlot *lr_slot(LoadRecord *r, const char *name, int make) {
  unsigned b = lr_hash(0, 0, name);
  for (int k = r->slot_head[b]; k >= 0; k = r->slot[k].next)
    if (sp_streq(r->slot[k].name, name)) return &r->slot[k];
  if (!make) return NULL;
  r->slot = lr_grow(r->slot, &r->cslot, r->nslot, sizeof *r->slot);
  int k = r->nslot++;
  r->slot[k] = (LrSlot){ .name = name, .first = -1, .next = r->slot_head[b], .points = -1 };
  r->slot_head[b] = k;
  return &r->slot[k];
}

/* Presence belongs to the flat slot, regardless of the lexical owner.
   Index the histories once per build, by their current lowered names.
   Regions are incomparable, so each keeps its own earliest completions. */
static void lr_slot_index(Compiler *c) {
  LoadRecord *r = elab_fresh(c);
  if (r->slot_head && r->slot_builds == r->builds && r->slot_entries == r->nentries) return;
  if (!r->slot_head) r->slot_head = sp_xmalloc(sizeof(int) * LR_BUCKETS);
  for (int b = 0; b < LR_BUCKETS; b++) r->slot_head[b] = -1;
  r->nslot = r->nslotp = 0;
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a != -2 - (int)ELAB_CONST) continue;
    for (int j = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      const char *name = lr_const_slot_name(c->nt, v->node);
      if (!name) continue;
      LrSlot *s = lr_slot(r, name, 1);
      LoadPoint p = elab_point_done(c, v->node), q = elab_point_from(c, v->node);
      int k = s->points;
      while (k >= 0 && r->slotp[k].region != p.region) k = r->slotp[k].next;
      if (k < 0) {
        r->slotp = lr_grow(r->slotp, &r->cslotp, r->nslotp, sizeof *r->slotp);
        k = r->nslotp++;
        r->slotp[k] = (LrSlotPoint){ p.region, INT_MAX, INT_MAX, s->points };
        s->points = k;
      }
      LrSlotPoint *t = &r->slotp[k];
      if (p.seq < t->any) t->any = p.seq;
      if (!v->may && p.seq < t->sure) t->sure = p.seq;
      if (lr_const_plain(c, v->node)) {
        if (s->first < 0 || elab_cmp(p, s->done) == PROG_BEFORE) { s->first = v->node; s->done = p; }
      }
      else {
        if (!s->other || elab_cmp(q, s->from) == PROG_BEFORE) s->from = q;
        else if (elab_cmp(q, s->from) == PROG_UNKNOWN) s->from = (LoadPoint){ -1, -1, -1 };
        s->other = 1;
      }
    }
  }
  r->slot_builds = r->builds; r->slot_entries = r->nentries;
}

/* Any sure completed write suffices, including nil and before a later
   conditional update; no possible earlier write answers NO. */
int elab_const_slot_present_at(Compiler *c, const char *name, LoadPoint p) {
  if (!lr_ready(c, p)) return ELAB_UNKNOWN;
  lr_slot_index(c);
  LoadRecord *r = c->lrec;
  const LrSlot *s = lr_slot(r, name, 0);
  int unsure = 0;
  for (int k = s ? s->points : -1; k >= 0; k = r->slotp[k].next) {
    const LrSlotPoint *t = &r->slotp[k];
    if (p.region < 0 || t->region != p.region) unsure = 1;
    else if (t->sure < p.seq) return ELAB_YES;
    else if (t->any < p.seq) unsure = 1;
  }
  return unsure ? ELAB_UNKNOWN : ELAB_NO;
}

/* The first plain write, and whether another form may precede it.
   Settled values are the caller's fact, order is the record's. */
int elab_const_first_write(Compiler *c, const char *name, int *early) {
  lr_slot_index(c);
  const LrSlot *s = lr_slot(c->lrec, name, 0);
  *early = s && s->other && (s->first < 0 || elab_cmp(s->from, s->done) != PROG_AFTER);
  return s ? s->first : -1;
}

/* What owner holds of name at p under key: for LR_KEY_EITHER its constant,
   else its autoload registration */
static int lr_owner_last(Compiler *c, int key, int owner, const char *name, LoadPoint p, int late, const LrDef **out) {
  LoadRecord *r = c->lrec;
  int o = lr_last_before(c, lr_hist(r, key == LR_KEY_EITHER ? LR_KEY_CONST : key, owner, name, 0), NULL, p, late, 0, out);
  return o != ELAB_NO || key != LR_KEY_EITHER ? o : lr_last_before(c, lr_hist(r, LR_KEY_AUTO, owner, name, 0), NULL, p, late, 0, out);
}

/* The constants of cls and its ancestors at p: its own, its mixins' (the
   last first), then its superclass's, and with top Object's after a
   class's. A scoped read (`A::B`) leaves Object's out, as CRuby does. */
static int lr_const_in(Compiler *c, int cls, const char *name, LoadPoint p, int late, int top, const LrDef **out, int depth, int key) {
  LoadRecord *r = c->lrec;
  cls = lr_object_as_main(c, cls);   /* (a read in the reopened Object starts at main's list, as CRuby's one Object) */
  /* the superclass steps are a loop, as lr_search's; an unsure mixin on
     the way makes the answer unknown */
  int unsure = 0, o;
  for (;; depth++) {
    if (depth > lr_chain_bound(c)) { o = ELAB_UNKNOWN; break; }
    if (cls < LR_MAIN) {
      o = ELAB_UNKNOWN;
      for (int i = 0; builtin_class_at(i); i++) {
        const BuiltinClass *b = builtin_class_at(i);
        if (b->id == cls && builtin_mixin_module_id(b->name)) { o = is_constless_builtin_name(b->name) ? ELAB_NO : ELAB_UNKNOWN; break; }
      }
      break;
    }
    /* a class's ancestors in the method search's order (lr_search_one):
       its prepends, the last first, its own constants, its includes, the
       last first, none of them a module already among the ancestors where
       it runs. main's mixins and the Object reopening's are one class's:
       CRuby's Object, merged by where each ran */
    int oc = cls == LR_MAIN ? comp_core_class(c, CORE_OBJECT) : -1, found = 0, own = 0;
    LrClass *k = lr_class(r, cls), *ok = oc >= 0 ? lr_class(r, oc) : NULL;
    for (int pass = 0; pass < 2 && !found && !own; pass++) {
      if (pass == 1) {
        if ((o = lr_owner_last(c, key, lr_const_owner(cls), name, p, late, out)) != ELAB_NO) { own = 1; break; }
        if (cls >= 0 && builtin_mixin_module_id(c->classes[cls].name) &&
            !is_constless_builtin_name(c->classes[cls].name)) { o = ELAB_UNKNOWN; own = 1; break; }
      }
      for (int i = k ? k->nmix - 1 : -1, j = ok ? ok->nmix - 1 : -1; i >= 0 || j >= 0; ) {
        int po = i >= 0 && j >= 0 ? elab_cmp(elab_point_of(c, k->mix[i].node), elab_point_of(c, ok->mix[j].node)) : PROG_AFTER;
        if (po == PROG_UNKNOWN) unsure = 1;   /* (which one leads is not known) */
        int fk = i >= 0 && (j < 0 || po != PROG_BEFORE);
        LrClass *lk = fk ? k : ok;
        int ix = fk ? i-- : j--;
        LrMixin *m = &lk->mix[ix];
        if (m->kind != (pass == 0 ? LR_PREPEND : LR_INCLUDE)) continue;
        int b = lr_mixed_before(c, m, p, late, elab_mixin_may(c, m));
        if (b == ELAB_NO) continue;
        int dup = lr_mixin_dup(c, fk ? cls : oc, 0, lk, ix);
        if (dup == ELAB_YES) continue;
        if (dup == ELAB_UNKNOWN) unsure = 1;
        int mo = lr_const_in(c, lr_mixin_class(c, m), name, p, late, top, out, depth + 1, key);
        if (mo == ELAB_YES && b == ELAB_YES) { found = 1; break; }
        if (mo != ELAB_NO) unsure = 1;
      }
    }
    if (own) break;
    if (found) { o = ELAB_YES; break; }
    int sup = lr_super(c, cls);
    if (sup == LR_MAIN && !top) sup = LR_UNKNOWN_CLASS;
    if (sup < LR_MAIN) { o = ELAB_NO; break; }
    cls = sup;
  }
  return unsure ? ELAB_UNKNOWN : o;
}

/* The class whose body is node's lexical scope (cref): the nearest class or
   module body around its statement. A class_eval or class builder's block
   keeps the scope it is written in. LR_UNKNOWN_CLASS in `class << x`. */
static int lr_cref(Compiler *c, int e) {
  const LoadRecord *r = c->lrec;
  for (int f = e >= 0 ? r->st[e].frame : -1; f >= 0; f = r->st[f].frame) {
    NodeKind k = nt_kind(c->nt, r->st[f].node);
    if (k == NK_SingletonClassNode) return LR_UNKNOWN_CLASS;
    if (nt_is_class_or_mod_kind(k)) return elab_header_class(c, r->st[f].node, NULL, NULL);
  }
  return LR_MAIN;
}

/* The next of the source's constant writes of `name` after index i (-1: the first), or -1 for none; with
   `values`, only writes that give it a value (`O = Object`, `ERR = e`, `K = e.class`), not class or module headers */
static int lr_srcw_next(const LoadRecord *r, const NodeTable *nt, const char *name, int i, int values) {
  for (i++; i < r->nsrcw; i++) {
    NodeKind wk = nt_kind(nt, r->srcw[i].node);
    if (sp_streq(r->srcw[i].name, name) && !(values && (nt_is_class_or_mod_kind(wk)))) return i;
  }
  return -1;
}

/* An unknown singleton owner has no constant table the record can search.
   A source write in such a body can hide an enclosing constant; after
   lexical lookup, a source write can belong to an unsearched ancestor. */
static int lr_singleton_const_written(Compiler *c, const char *name, int own) {
  const LoadRecord *r = c->lrec;
  const int *par = NULL;
  for (int i = lr_srcw_next(r, c->nt, name, -1, 0); i >= 0; i = lr_srcw_next(r, c->nt, name, i, 0)) {
    if (!par) par = comp_parent_map(c);
    /* (a write at a file's top level is Object's, which the lookup has
       searched: `class Time` reopening the builtin in a library) */
    if (!own) {
      if (elab_lexical_header(c->nt, par, r->srcw[i].node) >= 0) return 1;
      continue;
    }
    for (int a = par[r->srcw[i].node]; a >= 0; a = par[a]) {
      NodeKind k = nt_kind(c->nt, a);
      if (k == NK_SingletonClassNode) return 1;
      if (nt_is_class_or_mod_kind(k)) break;
    }
  }
  return 0;
}

/* What constant `name` read in node's lexical scopes resolves to at p, as
   CRuby resolves it there: each lexical scope's own constants, innermost
   first, then the ancestors of the innermost (Object's last) */
static int lr_const_at(Compiler *c, int node, const char *name, LoadPoint p, const LrDef **out, int key) {
  LoadRecord *r = elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1, late = p.region < 0, first = LR_MAIN;
  int singleton = 0, sgowner = 0;
  if (e < 0 || !name) return ELAB_UNKNOWN;
  for (int g = r->st[e].frame; g >= 0; g = r->st[g].frame) {   /* the class and module bodies around it */
    NodeKind k = nt_kind(c->nt, r->st[g].node);
    if (k == NK_SingletonClassNode) {
      int owner = lr_singleton_owner(c, g);
      if (!owner && lr_singleton_const_written(c, name, 1)) return ELAB_UNKNOWN;
      if (first == LR_MAIN && !singleton) { singleton = 1; sgowner = owner; }
      int o = owner ? lr_owner_last(c, key, owner, name, p, late, out) : ELAB_NO;
      if (o != ELAB_NO) return o;
      continue;
    }
    if (!nt_is_class_or_mod_kind(k)) continue;
    int ci = elab_header_class(c, r->st[g].node, NULL, NULL);
    if (ci < 0) return ELAB_UNKNOWN;
    if (first == LR_MAIN && !singleton) first = ci;
    int o = lr_owner_last(c, key, lr_const_owner(ci), name, p, late, out);
    if (o != ELAB_NO) return o;
  }
  /* then the innermost scope's ancestors, and Object's for a module too:
     a lexical read falls back to Object */
  for (int cls = sgowner ? lr_super(c, -sgowner - 2) : LR_UNKNOWN_CLASS, depth = 0;
       singleton && cls >= 0 && depth < lr_chain_bound(c); cls = lr_super(c, cls), depth++) {
    int o = lr_owner_last(c, key, lr_sg_const_owner(cls), name, p, late, out);
    if (o != ELAB_NO) return o;
  }
  int o = lr_const_in(c, first, name, p, late, 1, out, 0, key);
  if (o == ELAB_NO && first != LR_MAIN && lr_super(c, first) == LR_UNKNOWN_CLASS) o = lr_const_in(c, LR_MAIN, name, p, late, 1, out, 0, key);
  if (o == ELAB_NO && singleton && lr_singleton_const_written(c, name, 0)) o = ELAB_UNKNOWN;
  return o;
}

/* What constant `name` of class owner's own (LR_MAIN: Object's) was
   before p, as CRuby's `class X` asks its cbase (rb_const_defined_at): no
   lexical scope's and no ancestor's. *out: on ELAB_YES the write or header
   found; on ELAB_UNKNOWN the last one that may have run before p (one that
   may not have run, or one in another region), else NULL. */
int elab_const_own_at(Compiler *c, int owner, const char *name, LoadPoint p, const LrDef **out) {
  if (out) *out = NULL;
  /* a point the walk has not recorded up to answers nothing; a header
     at no point (in a lambda or a block run later) may run after any
     write the walk has recorded */
  if (!c->lrec || owner < LR_MAIN || !name || (!lr_ready(c, p) && (p.region >= 0 || !c->lrec->walk))) return ELAB_UNKNOWN;
  const LrHist *h = lr_hist(c->lrec, -2 - (int)ELAB_CONST, lr_const_owner(owner), name, 0);
  const LrDef *d = NULL;
  int o = lr_ready(c, p) ? lr_last_before(c, h, NULL, p, p.region < 0, 0, &d) : ELAB_UNKNOWN;
  for (int i = h ? h->n - 1 : -1; o == ELAB_UNKNOWN && i >= 0; i--) {
    int at = elab_cmp(elab_point_of(c, h->v[i].node), p);
    if (at == PROG_BEFORE || at == PROG_UNKNOWN) { d = &h->v[i]; break; }
  }
  if (out && o != ELAB_NO) *out = d;
  return o;
}

/* Until N2b: reads after the write still name the header's class by
   name. So a header whose owner holds nothing of its leaf before it, and
   writes it later to hold a class (`class A ... end; A = Foo`), keeps the
   answer it had before the record: it reopens the class the write holds,
   as CRuby's header would not, and every read of A then answers for that
   class. The write the walk has not reached yet, by the source's writes
   (elab_note_const_writes): the first of the leaf whose lexical scope is
   owner's body, the top level for Object (main); -1 for none. */
/* The class or module header (or `class << x`) whose body is node id's
   lexical scope, by the parent map par; -1 for a file's top level. A
   method's or a block's body keeps the scope it is written in; a header's
   superclass expression is in the scope around the header. */
int elab_lexical_header(const NodeTable *nt, const int *par, int id) {
  for (int a = par[id], from = id; a >= 0; from = a, a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if ((nt_is_module_body_kind(k)) && nt_ref(nt, a, "body") == from) return a;
  }
  return -1;
}

static int lr_later_alias(Compiler *c, int owner, const char *name) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  for (int i = lr_srcw_next(r, nt, name, -1, 0); i >= 0; i = lr_srcw_next(r, nt, name, i, 0)) {
    int w = r->srcw[i].node, in = LR_MAIN;
    if (nt_kind(nt, w) != NK_ConstantWriteNode || !sp_streq(lr_written_name(nt, w), name)) continue;
    if (!par) par = comp_parent_map(c);
    int a = elab_lexical_header(nt, par, w);
    if (a >= 0) in = nt_kind(nt, a) == NK_SingletonClassNode ? LR_UNKNOWN_CLASS : elab_header_class(c, a, NULL, NULL);
    if (in == owner) return w;
  }
  return -1;
}

/* As the scope walk reaches class or module header `node`, which stands
   at *pos, before registration opens its class: its entity, (owner, leaf).
   `class X` names X in the class whose body is its lexical scope (a
   class_eval or class builder's block keeps the scope it is written in, as
   lr_cref reads it), `class A::B` B in the class A names there, `class ::B`
   B in Object. Then what the owner itself held of the leaf before the
   header: a header's class, which this one reopens; a write, an alias; or
   nothing, a new class. Where the record cannot tell (a write that may
   not have run, one in another region, a header at no point), the last
   write that may have run before it. Returns the write the header's name
   aliases (a ConstantWriteNode), -1 for none. */
/* What owner held of leaf before point p, for a header's or a builder's
   entity (elab_const_own_at): Object's constants are the top level's, so
   a header in `class Object`'s body and one at the top level name one
   constant; where the one owner holds nothing, the other is asked. */
static int lr_class_by_written_path_at(Compiler *c, ElabNames *nx, int p, int read);
static int lr_entity_own_at(Compiler *c, int owner, const char *leaf, LoadPoint p, const LrDef **d) {
  int v = elab_const_own_at(c, owner, leaf, p, d);
  int obj = comp_core_class(c, CORE_OBJECT);
  if (v == ELAB_NO && (owner == LR_MAIN || (obj >= 0 && owner == obj))) {
    const LrDef *d2 = NULL;
    int v2 = elab_const_own_at(c, owner == LR_MAIN ? obj : LR_MAIN, leaf, p, &d2);
    if (v2 != ELAB_NO) { *d = d2; return v2; }
  }
  return v;
}
/* The constant path `path` of node (a `class << A::B` header's), placed
   now at node's child position, as the walk places it next: the record
   resolves it there (elab_class_ref_at) before the walk reaches it */
void elab_place_path(Compiler *c, int node, int path, const ElabPos *pos) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (!r || !r->walk || pos->e < 0 || path < 0) return;
  lr_fit(r, nt->count);
  ElabPos q = elab_child(c, node, path, pos);
  for (int x = path; x >= 0 && (nt_is_const_ref_kind(nt_kind(nt, x)));
       x = nt_kind(nt, x) == NK_ConstantPathNode ? nt_ref(nt, x, "parent") : -1)
    lr_place(r, x, &q);
}
int elab_header_entity(Compiler *c, int node, const ElabPos *pos) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  int cp = nt_ref(nt, node, "constant_path");
  if (!r || !r->walk || pos->e < 0 || cp < 0) return -1;
  /* the constant path is the header's own: placed now, as the walk places
     it next, for the lookup of its parent */
  lr_fit(r, nt->count);
  ElabPos q = elab_child(c, node, cp, pos);
  for (int x = cp; x >= 0 && (nt_is_const_ref_kind(nt_kind(nt, x)));
       x = nt_kind(nt, x) == NK_ConstantPathNode ? nt_ref(nt, x, "parent") : -1)
    lr_place(r, x, &q);
  LrHeader *h = lr_header(r, node, 1);
  NodeKind k = nt_kind(nt, cp);
  int par = k == NK_ConstantPathNode ? nt_ref(nt, cp, "parent") : -1;
  free(h->leaf);
  h->leaf = sp_xstrdup(lr_written_name(nt, cp));
  h->owner = k == NK_ConstantReadNode ? lr_cref(c, r->at[node]) : par < 0 ? LR_MAIN : lr_class_ref_at(c, par, NULL);
  /* (a path through a builtin the program does not reopen, `module
     Comparable::Ext::Group`: the class of the program its Ruby name names) */
  unsigned long long ow = nt_work_now();   /* (the scale test counts the walk's header lookups as a step) */
  if (h->owner < LR_MAIN && par >= 0) h->owner = lr_class_by_written_path_at(c, NULL, par, -1);
  nt_work_step("elab_header_owner", ow);
  if (h->owner < LR_MAIN) h->owner = LR_UNKNOWN_CLASS;
  const LrDef *d = NULL;
  h->verdict = lr_entity_own_at(c, h->owner, h->leaf, elab_point_of(c, node), &d);
  h->found = d ? d->node : -1;
  h->want = d ? lr_class_of(c, d, NULL) : h->verdict == ELAB_NO ? LR_NEW : LR_UNKNOWN_CLASS;
  /* Object's constant of a builtin's name the program has not written yet
     is the builtin's: the header reopens it, at the top level or in
     `class Object` */
  if (h->want == LR_NEW && (h->owner == LR_MAIN || h->owner == comp_core_class(c, CORE_OBJECT)) &&
      (is_builtin_class_name(h->leaf) || is_builtin_module_name(h->leaf)))
    h->want = LR_BUILTIN;
  if (h->verdict == ELAB_NO && (h->found = lr_later_alias(c, h->owner, h->leaf)) >= 0) h->want = LR_LATER_ALIAS;
  return h->found >= 0 && nt_kind(nt, h->found) == NK_ConstantWriteNode ? h->found : -1;
}

/* ...and, as the walk reaches a class builder's write `node` (`X =
   Class.new do`, `A::B = Struct.new(:a)`), before registration makes its
   class: the owner of the name it writes, as a header's: the class whose
   body is its lexical scope for `X =`, the class A names there for `A::B
   =`, Object for `::B =`. (Only the owner: the builder's class is made at
   the write, and no entity verdict is asked of it.) */
void elab_builder_entity(Compiler *c, int node, const ElabPos *pos) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (!r || !r->walk || pos->e < 0) return;
  NodeKind k = nt_kind(nt, node);
  int owner;
  if (k == NK_ConstantWriteNode) owner = lr_cref(c, pos->e);
  else if (k == NK_ConstantPathWriteNode) {
    int t = nt_ref(nt, node, "target"), par = t >= 0 ? nt_ref(nt, t, "parent") : -1;
    if (t < 0) return;
    if (par >= 0) {
      lr_fit(r, nt->count);
      ElabPos q = elab_child(c, node, t, pos);
      for (int x = par; x >= 0 && (nt_is_const_ref_kind(nt_kind(nt, x)));
           x = nt_kind(nt, x) == NK_ConstantPathNode ? nt_ref(nt, x, "parent") : -1)
        lr_place(r, x, &q);
    }
    owner = par < 0 ? LR_MAIN : lr_class_ref_at(c, par, NULL);
  }
  else return;
  LrHeader *h = lr_header(r, node, 1);
  h->owner = owner < LR_MAIN ? LR_UNKNOWN_CLASS : owner;
  /* ...and, as a header's, what the owner held of the leaf before it: the
     class a write of the name there made, which registration finds
     again (`X = Class.new unless defined?(X)` after an X), or nothing, a
     new class */
  int t = k == NK_ConstantPathWriteNode ? nt_ref(nt, node, "target") : node;
  const char *leaf = t >= 0 ? lr_written_name(nt, t) : NULL;
  if (!leaf) return;
  free(h->leaf);
  h->leaf = sp_xstrdup(leaf);
  const LrDef *d = NULL;
  h->verdict = lr_entity_own_at(c, h->owner, h->leaf, elab_point_of(c, node), &d);
  h->found = d ? d->node : -1;
  h->want = d ? lr_class_of(c, d, NULL) : h->verdict == ELAB_NO ? LR_NEW : LR_UNKNOWN_CLASS;
}

static const char *lr_class_name(Compiler *c, int cls) {
  return cls == LR_MAIN ? "main" : cls == LR_NEW ? "new" : cls >= 0 && cls < c->nclasses ? c->classes[cls].name : "?";
}

/* ...and the class registration opened there (made: a new one), which
   the map answers from here on. Registration picks it by qualify's
   spelling of the name; check mode reports a header whose entity names
   another class: a reopen where CRuby makes a class, a new class where
   CRuby reopens one, or another class than the one CRuby reopens. A
   header whose class the record does not know (an alias of a value it
   cannot follow, an owner it does not know) is counted apart. */
void elab_header_opened(Compiler *c, int node, int cls, int made) {
  LoadRecord *r = lr_get(c);
  LrHeader *h = lr_header(r, node, 1);
  h->cls = cls >= 0 ? cls : LR_UNKNOWN_CLASS;
  int core = cls >= 0 ? c->classes[cls].core_slot : -1;
  if (core >= 0) r->core[core] = cls + 1;
  if (!r->check || !r->walk || !h->leaf) return;
  NodeKind fk = h->found >= 0 ? nt_kind(c->nt, h->found) : NK_NilNode;
  if (h->want == LR_LATER_ALIAS) { lr_family(r, "class header, alias written after it (until N2b)")->asked++; return; }
  if (h->want < 0 && h->want != LR_NEW && h->want != LR_BUILTIN) {
    lr_family(r, h->found >= 0 && !nt_is_class_or_mod_kind(fk) ? "class header, alias" : "class header, not known")->asked++;
    return;
  }
  LrCheck *f = lr_family(r, "class header entity");
  f->asked++;
  const char *kind = h->want == LR_BUILTIN ? NULL : h->want == LR_NEW && !made ? "reopen-not-new" : h->want >= 0 && made ? "new-not-reopen" :
                     h->want >= 0 && h->cls != h->want ? "other-class" : NULL;
  if (!kind) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char d[96];
  lr_node_desc(c, node, d, sizeof d);
  fprintf(stderr, "spinel-elab-check: header node=%s kind=%s class=%s entity=%s::%s want=%s\n", d, kind,
          lr_class_name(c, h->cls), lr_class_name(c, h->owner), h->leaf, lr_class_name(c, h->want));
}

/* ---- hooks fire per point (#9898) ----
   CRuby calls a class's hooks where their event happens: `inherited` on the
   superclass as a class is made, `method_added` as a def, an attr, an
   alias or a define_method adds a method. Whether a hook is live then is
   the record's question at the event's point (elab_method_at): a version
   the program defined before it, an ancestor's reached through a mixin or
   an extend the walk has passed, or none. ELAB_YES and ELAB_UNKNOWN (a
   conditional version, an unplaced file) fire, as the program has always
   run them; ELAB_NO fires nothing, as Class#inherited and the other core
   hooks are no-ops. A fired hook is a call spliced through the walk's host,
   which the walk reaches next and records at the point it stands, and the
   call plan binds there (call_target). */

/* A node of type ty at the line and file of node like */
static int lr_made(NodeTable *nt, int like, const char *ty) {
  int id = nt_new_node(nt, ty);
  if (id < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  nt_copy_loc(nt, id, like);
  return id;
}

/* The call of hook `hook` with one argument (the node arg, or a symbol named
   argname), at the line of node like: `recv.__send__(:hook, arg)` on an
   explicit receiver (a private hook runs too, as CRuby runs it), or the bare
   call `hook(arg)` for recv -1, which runs for the class whose body it
   stands in */
static int lr_hook_call(Compiler *c, int like, int recv, const char *hook, int arg, const char *argname) {
  NodeTable *nt = (NodeTable *)c->nt;
  int call = lr_made(nt, like, "CallNode"), args = lr_made(nt, like, "ArgumentsNode");
  if (!arg) {
    arg = lr_made(nt, like, "SymbolNode");
    nt_node_set_str(nt, arg, "value", argname);
  }
  if (recv < 0) {
    nt_node_set_arr(nt, args, "arguments", &arg, 1);
    nt_node_set_str(nt, call, "name", hook);
  }
  else {
    int sym = lr_made(nt, like, "SymbolNode"), av[2] = { sym, arg };
    nt_node_set_str(nt, sym, "value", hook);
    nt_node_set_arr(nt, args, "arguments", av, 2);
    nt_node_set_str(nt, call, "name", "__send__");
    nt_node_set_ref(nt, call, "receiver", recv);
  }
  nt_node_set_ref(nt, call, "arguments", args);
  return call;
}

/* `Super.__send__(:inherited, self)` first in the body of the class header
   or builder at node, as the walk makes the class (elab_rec_open) with a
   constant superclass: the call CRuby makes before the class's body runs, or,
   for Class.new(B), before its block does and before the constant is
   written. A reopening makes no class and calls nothing. The superclass's
   `inherited` at the header's point decides (a hook the program removed, or
   defines after the class, is not live there). A version the record cannot
   place fires, and so does a superclass it does not hold a class for (a
   Struct or Data class, registered after the walk): the call binds to the
   hook the program has, or is a no-op row (builtin_ops.c). A core class the
   program does not reopen fires nothing. */
static int lr_hook_body_def(Compiler *c, int cls, const char *hook);
static void lr_fire_inherited(Compiler *c, int node) {
  LoadRecord *r = c->lrec;
  NodeTable *nt = (NodeTable *)c->nt;
  HostStep *h = elab_walk_host(c);
  int sc = class_def_super(nt, node);
  if (!h || sc < 0 || !class_def_is_class(nt, node) || !lr_named(c, "inherited") ||
      (!nt_is_const_ref_kind(nt_kind(nt, sc))))
    return;
  /* the superclass reference stands at the header's point, which the walk
     places it at next */
  lr_fit(r, nt->count);
  lr_place_ref(r, nt, sc, r->at[node], 0);
  int sup = lr_class_ref_at(c, sc, NULL);
  /* a superclass written as a path from a core constant (`Errno::EMFILE`) is
     the core class the whole path names, not its last segment */
  char path[256];
  const char *sn = lr_written_name(nt, sc);
  if (nt_kind(nt, sc) == NK_ConstantPathNode && lr_core_path_text(c, sc, path, sizeof path)) sn = path;
  if (sup < 0 && sup != LR_LATER && (is_builtin_class_name(sn) || is_builtin_exception_name(sn)) && !lr_reopened(r, sn)) return;
  if (sup >= 0 && elab_method_at(c, sup, "inherited", 1, elab_point_of(c, node), NULL) == ELAB_NO && !lr_hook_body_def(c, sup, "inherited")) return;
  int body = class_def_body(nt, node), bn = 0;
  if (body < 0) {
    body = lr_made(nt, node, "StatementsNode");
    nt_node_set_arr(nt, body, "body", NULL, 0);
    class_def_set_body(nt, node, body);
  }
  const int *bv = nt_arr(nt, body, "body", &bn);
  int *out = malloc(sizeof(int) * (size_t)(bn + 1)), recv = nt_clone_subtree(nt, sc);
  if (!out || recv < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  int call = lr_hook_call(c, node, recv, "inherited", lr_made(nt, node, "SelfNode"), NULL);
  nt_node_set_int(nt, call, "class_recv", 1);   /* (a superclass is a class: the receiver is proven one) */
  nt_pass_flag_set(nt, call, NT_PF_EVENT_HOOK);
  out[0] = call;
  if (bn) memcpy(out + 1, bv, sizeof(int) * (size_t)bn);
  nt_node_set_arr(nt, body, "body", out, bn + 1);
  free(out);
  comp_grow_node_arrays(c);
  host_splice(c, h, node, body, 0, 1, NULL, NULL);
  comp_grow_node_arrays(c);
}

/* The definition form whose hooks a version of kind kind fires
   (definition_form_hooks); NULL for a version it calls none for. A
   visibility word (`private :a`) is one only where it gives the class an
   entry of its own, which elab_fire_after decides. */
static const char *lr_event_form(LrKind kind) {
  switch (kind) {
    case LR_DEF: case LR_DEFINE_METHOD: case LR_READER: case LR_WRITER: case LR_ALIAS: case LR_VIS: return "define_method";
    case LR_COPY: return "module_function";
    case LR_UNDEF: return "undef_method";
    case LR_REMOVE: return "remove_method";
    default: return NULL;
  }
}

/* The hook CRuby calls for a version of kind kind added to a class
   (singleton class when sg), NULL for none */
static const char *lr_event_hook(LrKind kind, int sg) {
  const char *form = lr_event_form(kind), *hook[2];
  return form && definition_form_hooks(form, sg, hook) ? hook[0] : NULL;
}

/* Does the program define a hook a version fires (lr_event_hook)? */
static int lr_event_hooks(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r->evhooks) {
    const LrKind kinds[] = { LR_DEF, LR_UNDEF, LR_REMOVE };
    r->evhooks = 1;
    for (int sg = 0; sg < 2; sg++)
      for (int k = 0; k < (int)(sizeof kinds / sizeof *kinds); k++)
        if (lr_named(c, lr_event_hook(kinds[k], sg))) r->evhooks = 2;
  }
  return r->evhooks == 2;
}

/* A version the walk has recorded at the statement it is recording
   (ElabRec.cur) whose hook the program may define, noted for the scope walk
   to fire as it leaves the statement. Only a version on the class whose
   body stands: its `self` names the receiver. */
static void lr_event(ElabRec *x, int cls, int sg, const char *name, LrKind kind, int node, int vis) {
  LoadRecord *r = x->r;
  const char *hook = lr_event_hook(kind, sg);
  if (x->unplaced || !r->walk || !hook || !name || cls < 0 || cls != x->cfc || (x->cfs != LR_FS_NONE && !(x->cfs == LR_FS_SCLASS && sg)) ||
      !lr_named(x->c, hook)) return;   /* (a hook the program defines nowhere is the core's no-op) */
  /* a conditional def is its branches' arms (named `m#__condN`), which run
     where the branch does, and a dispatcher that is no def of the program's:
     the hook is told the name the program wrote, once the arm ran */
  if (kind == LR_DEF && nt_int(x->c->nt, node, "cond_lone_disp", 0)) return;
  int arm = kind == LR_DEF && nt_int(x->c->nt, node, "cond_arm", 0) ? mf_arm_base_len(name) : -1;
  size_t len = arm >= 0 ? (size_t)arm : strlen(name);
  r->ev = lr_grow(r->ev, &r->cev, r->nev, sizeof *r->ev);
  char *copy = sp_xmalloc(len + 1);
  memcpy(copy, name, len);
  copy[len] = 0;
  r->ev[r->nev] = (LrEvent){ .stmt = x->cur, .cls = cls, .node = node, .mod = -1, .arg = -1, .sg = (unsigned char)sg,
                             .kind = (unsigned char)kind, .vis = (unsigned char)vis, .name = copy };
  r->nev++;
}

/* A node naming the class or module the header, or the class builder's write
   (`K = Class.new do`), `def` opens, for a call's receiver: the constant it
   is written under, cloned or made (-1: none to be had, as for a builder held
   in a local or written under a path, whose constant a read in its block
   cannot name: a bare call there). A bare call would bind to a top-level
   function of the hook's name before the class's own hook, as the call of a
   hook the class defines reaches it by the constant; the constant also runs
   the hook for the class whose body the call stands in (self.m would run it
   for the class that defines it). */
static int lr_frame_const(Compiler *c, int def) {
  NodeTable *nt = (NodeTable *)c->nt;
  int cp = class_def_path(nt, def), r;
  if (class_def_builder(nt, def) < 0)
    return nt_is_const_ref_kind(nt_kind(nt, cp)) ? nt_clone_subtree(nt, cp) : -1;
  if (!class_def_bare_key(c, def)) return -1;
  r = lr_made(nt, def, "ConstantReadNode");
  nt_node_set_str(nt, r, "name", class_def_bare_key(c, def));
  return r;
}

/* The receiver of a hook call after a statement in the body of `frame` (the
   header of a class or module, a class builder's write, or a `class << X`):
   the constant the class, module or builder is written under (lr_frame_const;
   -1, a bare call, for a body with none), or, in a singleton class's body, the
   constant `class << K` names, or, for `class << self`, the one the class
   around it is written under (self is the singleton class there). -2 for none
   to be had. */
static int lr_hook_recv(Compiler *c, int frame) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_kind(nt, frame) != NK_SingletonClassNode) return lr_frame_const(c, frame);
  int ex = nt_ref(nt, frame, "expression"), recv = -1;
  if (nt_kind(nt, ex) == NK_SelfNode) {
    const LrStmt *s = lr_stmt_of(c->lrec, frame);
    int up = s && s->frame >= 0 ? c->lrec->st[s->frame].node : -1;
    recv = up >= 0 && class_def_opens_frame(nt, up) ? lr_frame_const(c, up) : -1;
  }
  else if (nt_is_const_ref_kind(nt_kind(nt, ex))) recv = nt_clone_subtree(nt, ex);
  return recv < 0 ? -2 : recv;
}

/* Is the form at node `form` the statement itself, or an argument of the
   call that is (`private def m`, `memoize def m`, `private attr_accessor
   :a`)? A form deeper in a statement (a def used as a value) runs before the
   rest of its statement, whose effects the hook would follow. */
static int lr_form_leads(const NodeTable *nt, int stmt, int form) {
  if (form == stmt) return 1;
  int an = nt_kind(nt, stmt) == NK_CallNode ? nt_ref(nt, stmt, "arguments") : -1, n = 0;
  const int *v = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  for (int i = 0; i < n; i++) if (v[i] == form) return 1;
  return 0;
}

/* Is `hook` live on cls's singleton at p, or may it be: the record says so or
   does not know, or code it cannot follow ran on cls or a superclass before
   p (a class method that defines one), in a program that defines a method of
   that name somewhere */
/* Does owner k's opaque history hold code that may give it a hook: one
   that may define (LR_OPAQUE_DEFINES), but not an include, extend or
   prepend of core modules alone (`include Comparable`), which the record
   keeps as opaque since it does not hold the module, and which defines no
   method of the program's on the includer (#11040) */
/* Does node id give a class a const_missing: a def of that name, or a
   define_singleton_method or define_method naming it by a literal? */
static int lr_defines_const_missing(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  const char *nm = k == NK_DefNode || k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!nm) return 0;
  if (k == NK_DefNode) return is_const_missing_name(nm);
  if (!is_define_singleton_method_name(nm) && !is_define_method_name(nm)) return 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  if (ac < 1) return 0;
  const char *dn = an_literal_name(nt, av[0]);
  return dn && is_const_missing_name(dn);
}
/* Is constant read n (`Missing`, `Missing::Thing`) one whose first name
   the program defines nowhere -- no class or module of it, no constant
   write, no const_set or autoload naming it, no const_missing to answer
   it -- and no builtin has? Reading it raises NameError, so a mixin of it
   mixes nothing in (#11132). */
/* Cached program-wide root constant definitions and open-constant flag,
   used by lr_const_root_undefined / lr_const_names_open (called on every
   rescue clause during codegen). Rebuilt only when non-read, non-swap edits
   change the table; pure appends extend over [cnt .. nt->count). */
static const NodeTable *g_lrc_nt;
static unsigned g_lrc_base_ver;
static int g_lrc_cnt = -1, g_lrc_open;
static ANameHash g_lrc_roots;
static void lr_const_cache_scan(const NodeTable *nt, int from, int to) {
  for (int id = from; id < to; id++) {
    NodeKind ik = nt_kind(nt, id);
    const char *in = NULL;
    if (lr_defines_const_missing(nt, id)) { g_lrc_open = 1; continue; }
    if (nt_is_class_or_mod_kind(ik)) in = class_def_name(nt, id);
    else if (ik == NK_ConstantWriteNode || ik == NK_ConstantOrWriteNode ||
             nt_is_const_target_kind(ik))
      in = nt_str(nt, id, "name");
    else if (ik == NK_CallNode) {
      const char *cn = nt_str(nt, id, "name");
      if (cn && (sp_streq(cn, "const_set") || sp_streq(cn, "autoload"))) {
        int ac; const int *av = nt_call_args(nt, id, &ac);
        if (ac < 1) { g_lrc_open = 1; continue; }
        in = an_literal_name(nt, av[0]);
        if (!in) { g_lrc_open = 1; continue; }
      }
    }
    if (in && !anh_has(&g_lrc_roots, in)) anh_add(&g_lrc_roots, in);
  }
}
static int lr_const_swaps_harmless(const NodeTable *nt) {
  for (int i = 0; i < nt->nstr_swaps; i++) {
    const NtStrSwap *s = &nt->str_swaps[i];
    if (nt_kind(nt, s->id) != NK_CallNode) return 0;
    if (!sp_streq(s->key, "name")) continue;
    const char *a = s->old_val, *b = s->new_val;
    if ((a && (sp_streq(a, "const_set") || sp_streq(a, "autoload") || is_define_method_name(a) || is_define_singleton_method_name(a))) ||
        (b && (sp_streq(b, "const_set") || sp_streq(b, "autoload") || is_define_method_name(b) || is_define_singleton_method_name(b))))
      return 0;
  }
  return 1;
}
static int lr_const_cache_sync(const NodeTable *nt) {
  if (!lr_const_swaps_harmless(nt)) return 0;
  unsigned cur_base = nt->version - nt->read_version - nt->str_swap_ver;
  if (g_lrc_nt == nt && g_lrc_cnt >= 0 && nt->count >= g_lrc_cnt && g_lrc_base_ver == cur_base) {
    if (nt->count > g_lrc_cnt) {
      lr_const_cache_scan(nt, g_lrc_cnt, nt->count);
      g_lrc_cnt = nt->count;
    }
    return 1;
  }
  anh_free(&g_lrc_roots); memset(&g_lrc_roots, 0, sizeof g_lrc_roots);
  g_lrc_open = 0;
  lr_const_cache_scan(nt, 0, nt->count);
  g_lrc_nt = nt; g_lrc_base_ver = cur_base; g_lrc_cnt = nt->count;
  return 1;
}
static int lr_const_root_undefined(const NodeTable *nt, int n) {
  while (n >= 0 && nt_kind(nt, n) == NK_ConstantPathNode && nt_ref(nt, n, "parent") >= 0) n = nt_ref(nt, n, "parent");
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  const char *nm = nt_is_const_ref_kind(k) ? nt_str(nt, n, "name") : NULL;
  if (!nm || is_builtin_class_name(nm) || is_builtin_module_const_name(nm)) return 0;
  if (lr_const_cache_sync(nt)) return !g_lrc_open && !anh_has(&g_lrc_roots, nm);
  for (int id = 0; id < nt->count; id++) {
    NodeKind ik = nt_kind(nt, id);
    const char *in = NULL;
    if (lr_defines_const_missing(nt, id)) return 0;
    if (nt_is_class_or_mod_kind(ik)) in = class_def_name(nt, id);
    else if (ik == NK_ConstantWriteNode || ik == NK_ConstantOrWriteNode || ik == NK_ConstantTargetNode) in = nt_str(nt, id, "name");
    else if (ik == NK_ConstantPathTargetNode) in = nt_str(nt, id, "name");
    else if (ik == NK_CallNode) {
      const char *cn = nt_str(nt, id, "name");
      if (cn && (sp_streq(cn, "const_set") || sp_streq(cn, "autoload"))) {
        int ac; const int *av = nt_call_args(nt, id, &ac);
        if (ac < 1) return 0;
        in = an_literal_name(nt, av[0]);
        if (!in) return 0;   /* a computed name may be any */
      }
    }
    if (in && sp_streq(in, nm)) return 0;
  }
  return 1;
}
/* Does a const_set or an autoload of the program's name constant nm by a
   literal? */
static int lr_const_set_names(const NodeTable *nt, const char *nm) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !(sp_streq(cn, "const_set") || sp_streq(cn, "autoload"))) continue;
    int ac; const int *av = nt_call_args(nt, id, &ac);
    if (ac < 1) continue;
    const char *in = an_literal_name(nt, av[0]);
    if (in && sp_streq(in, nm)) return 1;
  }
  return 0;
}
/* Can a constant the program does not write by a literal name come to be,
   from a const_missing or from a const_set or autoload of a computed name? */
static int lr_const_names_open(const NodeTable *nt) {
  if (lr_const_cache_sync(nt)) return g_lrc_open;
  for (int id = 0; id < nt->count; id++) {
    NodeKind ik = nt_kind(nt, id);
    const char *nm = ik == NK_DefNode || ik == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    if (!nm) continue;
    if (lr_defines_const_missing(nt, id)) return 1;
    if (ik == NK_CallNode && (sp_streq(nm, "const_set") || sp_streq(nm, "autoload"))) {
      int ac; const int *av = nt_call_args(nt, id, &ac);
      if (ac < 1 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode)) return 1;
    }
  }
  return 0;
}
/* The segment of constant read n (`Missing`, `Known::Thing`) its lookup
   fails on, or -1: a first name the program defines nowhere
   (lr_const_root_undefined), or a name that a program class or module the
   path reaches does not hold, nor any of its ancestors, where the read
   runs, with nothing that could add it (lr_const_names_open). */
static int lr_const_path_fails(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int seg[16], ns = 0, x = n;
  for (; x >= 0 && nt_kind(nt, x) == NK_ConstantPathNode && nt_ref(nt, x, "parent") >= 0 && ns < 16; x = nt_ref(nt, x, "parent")) seg[ns++] = x;
  if (lr_const_root_undefined(nt, x)) return x;
  if (ns == 0 || ns == 16 || lr_const_names_open(nt)) return -1;
  for (int i = ns - 1; i >= 0; i--) {   /* from the root outward */
    int core = -1, pc = lr_class_ref_at(c, nt_ref(nt, seg[i], "parent"), &core);
    if (pc < 0 || core >= 0) return -1;   /* (a core class's constants are not the record's) */
    LoadPoint p = elab_point_of(c, seg[i]);
    const LrDef *d = NULL;
    int o = lr_const_in(c, pc, lr_written_name(nt, seg[i]), p, p.region < 0, 0, &d, 0, LR_KEY_EITHER);
    if (o == ELAB_NO) return seg[i];
    if (o != ELAB_YES) return -1;
  }
  return -1;
}
/* Is constant read n (`Later`, `Later::Thing`) one whose first name the
   program defines only further down: a name of its own (not a builtin's
   constant, Comparable, nor a reopening of one, nor one an autoload or a
   const_set names) that no lexical scope nor Object holds yet where the
   read runs at its point, with nothing that could add it? The first name's
   node, or -1. Asked of a mixin statement written where it runs (no
   receiver, or self): a hook's body runs at the include that fires it,
   where the point's scopes are not the ones its reads are written in. */
static int lr_const_root_later(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int x = n;
  while (x >= 0 && nt_kind(nt, x) == NK_ConstantPathNode && nt_ref(nt, x, "parent") >= 0) x = nt_ref(nt, x, "parent");
  if (x < 0 || nt_kind(nt, x) != NK_ConstantReadNode || !nt_str(nt, x, "name")) return -1;
  const char *rn = nt_str(nt, x, "name");
  LoadPoint rp = elab_point_of(c, x);
  const LrDef *rd = NULL;
  int rcore = -1;
  (void)lr_class_ref_at(c, x, &rcore);
  if (rp.region < 0 || rcore >= 0 || is_builtin_class_name(rn) || is_builtin_module_const_name(rn) ||
      lr_const_set_names(nt, rn) || lr_const_names_open(nt)) return -1;
  return lr_const_at(c, x, rn, rp, &rd, LR_KEY_EITHER) == ELAB_NO ? x : -1;
}
/* See analyze.h. Asked once the record is made, in a frame of its own, as
   elab_class_ref_at is. */
int elab_const_path_fails(Compiler *c, int node) {
  LoadRecord *r = lr_get(c);
  if (!r->recorded) return -1;
  if (r->walk || r->plan_depth) return lr_const_path_fails(c, node);
  int fail = -1;
  if (elab_plan_enter(c, node)) {
    fail = lr_const_path_fails(c, node);
    elab_plan_leave(c);
  }
  return fail;
}
/* Does owner k's opaque history hold code that may define (LR_OPAQUE_DEFINES)
   but a mixin of core modules, whose hooks are the core's no-ops, or of
   constants the program defines nowhere (a NameError)? */
static int lr_opaque_may_define(Compiler *c, int k) {
  const NodeTable *nt = c->nt;
  const LrHist *op = lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
  for (int j = 0; op && j < op->n; j++) {
    if (op->v[j].vis != LR_OPAQUE_DEFINES) continue;
    int n = op->v[j].node, core = 0;
    const char *nm = n >= 0 && nt_kind(nt, n) == NK_CallNode ? nt_str(nt, n, "name") : NULL;
    if (nm && is_mixin_call(nm)) {
      int ac; const int *av = nt_call_args(nt, n, &ac);
      core = ac > 0;
      /* (core modules, or constants the program defines nowhere: a NameError) */
      for (int q = 0; q < ac && core; q++)
        core = (nt_kind(nt, av[q]) == NK_ConstantReadNode && nt_str(nt, av[q], "name") &&
                is_builtin_module_const_name(nt_str(nt, av[q], "name")) &&
                lr_class_ref_at(c, av[q], NULL) < 0) || lr_const_root_undefined(nt, av[q]);
    }
    if (!core) return 1;
  }
  return 0;
}
/* Does a def a body makes, which the record holds (lr_body_held), define
   hook on the singleton of cls or of a class above it? The walk asks
   before the record orders that version (lr_body_versions comes after
   it), so such a hook may be live anywhere: its call is made, and the
   call plan answers it against the versions, the core's no-op where none
   is live yet (VK_NOOP). */
static int lr_hook_body_def(Compiler *c, int cls, const char *hook) {
  LoadRecord *r = c->lrec;
  int nd = 0;
  const LrSite *d = lr_name_range(r->defs, r->ndefs, sizeof *r->defs, hook, &nd);
  if (!nd) return 0;   /* (before the parents: the walk's map is built anew where the walk has none) */
  const int *par = lr_par(c, 1);
  for (int i = 0, tc, sg; i < nd; i++) {
    /* (the target first: a def whose class the walk has not reached yet is
       not asked, as its first answer, lr_body_held's, is kept) */
    if (!lr_body_target(c, par, r->n, d[i].node, 1, &tc, &sg) || !sg) continue;
    for (int a = cls, k = 0; a >= 0 && k < lr_chain_bound(c); a = lr_super(c, a), k++)
      if (a == tc) return lr_body_held(c, d[i].node);
  }
  return 0;
}
static int lr_hook_live(Compiler *c, int cls, const char *hook, LoadPoint p, const LrDef **d) {
  if (elab_method_at(c, cls, hook, 1, p, d) != ELAB_NO || lr_hook_body_def(c, cls, hook)) return 1;
  if (!lr_defines(c->lrec, hook)) return 0;
  for (int a = cls, i = 0; a >= 0 && i < lr_chain_bound(c); a = lr_super(c, a), i++)
    if (elab_opaque_before(c, a, p) != ELAB_NO && lr_opaque_may_define(c, a)) return 1;
  return 0;
}

/* Does the core define method `name` on a class (its singleton when sg): a
   Class row, or one of Object's instance methods */
static int lr_core_method(int sg, const char *name) {
  if (!sg) return builtin_object_method_known(name);
  for (int i = 0; i < bop_row_count(); i++) {
    const BuiltinOp *r = bop_row(i);
    if (r->recv == TY_CLASS && sp_streq(r->name, name)) return 1;
  }
  return 0;
}

/* What a mixin's hook puts after the mixin: one span of statements, each a
   scope of its own (host_splice), run in a frame of the locals `locals`
   but `gone` (NULL: not known, none) */
typedef struct { int *ids; int n; char *locals, *gone; } LrSpan;
typedef struct { LrSpan *v; int n, cap; } LrSpans;

static void lr_span_add(LrSpans *s, int *ids, int n, char *locals, const char *gone) {
  if (n <= 0) { free(ids); free(locals); return; }
  s->v = lr_grow(s->v, &s->cap, s->n, sizeof *s->v);
  s->v[s->n].ids = ids; s->v[s->n].n = n; s->v[s->n].locals = locals;
  s->v[s->n].gone = gone ? sp_xstrdup(gone) : NULL;
  if (gone && !s->v[s->n].gone) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  s->n++;
}

/* Does any name the program defines a mixin hook (lr_mix_hook)? */
static int lr_mix_hooks(Compiler *c) {
  return lr_named(c, "included") || lr_named(c, "extended") || lr_named(c, "prepended");
}

/* Is frame a class builder's write (`K = Class.new do`, `S = Struct.new(:a)
   do`, `d = Data.define(:x) do`): a body whose class is made at the write,
   which no constant names while the block runs */
static int lr_frame_builder(const NodeTable *nt, int frame) {
  if (frame < 0) return 0;
  if (class_def_builder(nt, frame) >= 0) return 1;
  NodeKind k = nt_kind(nt, frame);
  return (k == NK_ConstantWriteNode || k == NK_LocalVariableWriteNode) && class_def_is_record_call(nt, nt_ref(nt, frame, "value"));
}

/* Is statement s of a hook's body a plain extend of the class the hook
   fires on, `base.extend M, ...`: every module named, as the hook's own
   lexical scope resolves it (lr_class_ref_at climbs to the body the clone
   was made from), with no extended hook live at p, no extend_object of
   its own and no method_defined? of its own to become the class's, on a
   class with no extend of its own? Such a statement gives
   the class singleton methods only: it changes no answer of
   method_defined? on it. */
static int lr_hook_plain_extend(Compiler *c, int s, const char *param, int cls, LoadPoint p) {
  const NodeTable *nt = c->nt;
  if (s < 0 || nt_kind(nt, s) != NK_CallNode || nt_ref(nt, s, "block") >= 0) return 0;
  const char *nm = nt_str(nt, s, "name");
  int r = nt_ref(nt, s, "receiver");
  if (!nm || !sp_streq(nm, "extend") || r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode ||
      !nt_str(nt, r, "name") || !sp_streq(nt_str(nt, r, "name"), param)) return 0;
  int ac; const int *av = nt_call_args(nt, s, &ac);
  if (!av || ac < 1 || elab_method_at(c, cls, "extend", 1, p, NULL) != ELAB_NO) return 0;
  for (int i = 0; i < ac; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (!nt_is_const_ref_kind(k)) return 0;
    int mod = lr_class_ref_at(c, av[i], NULL);
    if (mod < LR_MAIN || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
    if (lr_hook_live(c, mod, "extended", p, NULL) || elab_method_at(c, mod, "extend_object", 1, p, NULL) != ELAB_NO) return 0;
    /* (its instance methods become the class's singleton methods: a predicate
       among them answers the guard itself, and one it or a module it
       includes undefines stops the lookup short of Module's: LR_MIXIN_STOPS
       keeps that stop, which the plain lookup drops) */
    static const char *const preds[] = { "method_defined?", "public_method_defined?" };
    for (int q = 0; q < 2; q++) {
      const LrDef *d = NULL;
      int unsure = 0, o = lr_search_one(c, mod, 0, preds[q], -1, p, p.region < 0, 0, &d, 0, &unsure, LR_MIXIN_STOPS);
      if (o != ELAB_NO || unsure) return 0;
    }
  }
  return 1;
}

/* A guard of the hook's body on the includer's method table, `base.include M
   unless base.method_defined?(:m)` (`if` too; public_method_defined?
   likewise): the question is of the class the hook fires on, at the mixin,
   which the record answers there -- a method the class holds or inherits,
   public or protected (a private one is not defined to method_defined?), or
   none. The predicate becomes the literal, which the walk reads as no
   condition (nt_pred_const): the mixin under it surely runs, or surely does
   not, and a capture of m on the class binds through it. One the record
   cannot decide (a def under a condition, a visibility word the run decides)
   stays a condition, as before. Only a guard among the body's own
   statements, on the parameter, with a literal name and the default inherit,
   is asked, of a class whose singleton the record shows no method_defined?
   of its own on; a name every object answers is the core's table, not the
   record's, and is left alone. The record shows the class as the mixin
   finds it, so only the guards ahead of any statement of the hook that
   calls anything (an include ahead of the guard may bring the method, a
   call may define it), but for a plain extend of the class
   (lr_hook_plain_extend: ActiveSupport::Concern's append_features runs
   one ahead of every included hook), are answered; the ones after such a
   statement stay conditions, as do the guards of a hook a statement fires
   among other modules' (`include A, B`: B's hook runs first). */
static void lr_hook_guard_fold_stmt(Compiler *c, int s, const char *param, int cls, LoadPoint p) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, s);
  if (!nt_is_cond_kind(k)) return;
  int e = nt_ref(nt, s, "predicate");
  if (e < 0 || nt_kind(nt, e) != NK_CallNode || nt_ref(nt, e, "block") >= 0) return;
  const char *nm = nt_str(nt, e, "name");
  int pub = nm && sp_streq(nm, "public_method_defined?");
  if (!nm || (!pub && !sp_streq(nm, "method_defined?"))) return;
  int r = nt_ref(nt, e, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || !nt_str(nt, r, "name") ||
      !sp_streq(nt_str(nt, r, "name"), param)) return;
  int ac; const int *av = nt_call_args(nt, e, &ac);
  if (!av || ac < 1 || ac > 2 || (ac == 2 && nt_kind(nt, av[1]) != NK_TrueNode)) return;
  const char *m = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                  nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
  if (!m || builtin_object_method_known(m)) return;
  /* (a class that defines the predicate itself answers it itself) */
  if (elab_method_at(c, cls, nm, 1, p, NULL) != ELAB_NO) return;
  int o = elab_method_at(c, cls, m, 0, p, NULL), ans;
  if (o == ELAB_NO) ans = 0;
  else if (o == ELAB_YES) {
    int vis = elab_method_vis_at(c, cls, m, 0, p);
    if (vis < 0) return;
    ans = pub ? vis == SP_VIS_PUBLIC : vis != SP_VIS_PRIVATE;
  }
  else return;
  comp_def_asked_add(c, m);
  nt_node_reset(nt, e, ans ? "TrueNode" : "FalseNode");
}

static void lr_hook_guard_fold(Compiler *c, int body, const char *param, int cls, LoadPoint p) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0, one = body;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  if (!st) { st = &one; n = body >= 0; }
  for (int i = 0; i < n; i++) {
    lr_hook_guard_fold_stmt(c, st[i], param, cls, p);
    /* (a statement that calls anything may have changed the class's table:
       the guards after it ask of a class the record does not show; an
       extend of modules whose extended hook is not live has not) */
    if (nt_subtree_has_kind(nt, st[i], NK_CallNode) && !lr_hook_plain_extend(c, st[i], param, cls, p)) break;
  }
}

/* The hook a mixin event v fires, after the mixin statement node in the body
   of frame (a class or module header), at point p: the version live on the
   module's singleton there (lr_hook_live) or none. A `def self.<hook>(base)`
   of the module's own body, run by a receiverless mixin, is spliced as the
   pre-walk splice splices it (incl_subst, incl_emit_stmt): base reads the
   includer's constant, self the module, and a `super` of its own, which
   reaches Module's hook, is nothing. One with a `return` of its own, the
   conditional dispatcher, a hook reached another way (`class <<
   self`, a module the module extends, define_singleton_method) or a version
   the record cannot name is called: `M.__send__(:included, K)`. A core
   class's reopening fires nothing: its mixins the builtin reopen steps
   read, and the pre-walk splice takes them. */
static void lr_fire_mixin(Compiler *c, const LrEvent *v, int node, int frame, LoadPoint p, LrSpans *out) {
  NodeTable *nt = (NodeTable *)c->nt;
  const LrDef *d = NULL;
  if (v->cls < 0 || v->cls >= c->nclasses || v->mod < 0 || v->mod >= c->nclasses) return;
  if (!lr_hook_live(c, v->mod, v->name, p, &d)) return;
  int dn = d ? d->node : -1;
  /* the includer: the frame's class, or the receiver a record-taken
     mixin names (`K.include(M)` at the top level or in another body) */
  int recv = nt_int(nt, node, "mixin_by_record", 0) ? nt_ref(nt, node, "receiver") : -1;
  /* a class builder's block (`S = Struct.new do include M end`): the constant
     is written when the block has run, so nothing names the class while it
     runs, as in CRuby; self in the block is the class, and the hook takes
     self, as the pre-walk splice gave it (a bare `extend`) */
  int base = recv >= 0 ? nt_clone_subtree(nt, recv) : lr_frame_builder(nt, frame) ? lr_made(nt, frame, "SelfNode") : lr_frame_const(c, frame);
  if (base < 0) return;   /* (a body with no constant to name its class by) */
  /* spliced: the module's own def self.<hook>(base), one required parameter
     (a keyword or a block parameter beside it as the pre-walk splice takes
     it: the mixin passes neither) */
  int ps = dn >= 0 && nt_kind(nt, dn) == NK_DefNode ? nt_ref(nt, dn, "parameters") : -1, rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  const LrStmt *ds = dn >= 0 ? lr_stmt_of(c->lrec, dn) : NULL;
  int hdr = ds && ds->frame >= 0 ? c->lrec->st[ds->frame].node : -1;
  int dr = dn >= 0 ? nt_ref(nt, dn, "receiver") : -1, hb = dn >= 0 ? nt_ref(nt, dn, "body") : -1;
  const char *param = rn == 1 ? nt_str(nt, rq[0], "name") : NULL;
  /* (a class builder's block is a body too: the hook's statements join it,
     as the pre-walk splice joined them, with self for `base` where no
     constant names the class) */
  int splice = param && dr >= 0 && nt_kind(nt, dr) == NK_SelfNode && hdr >= 0 && class_def_is_module(nt, hdr) &&
               nt_ref(nt, node, "receiver") < 0 && !nt_int(nt, dn, "cond_lone_disp", 0) &&
               (nt_kind(nt, frame) == NK_ClassNode || nt_kind(nt, frame) == NK_ModuleNode || lr_frame_builder(nt, frame)) &&
               !incl_hook_called(nt, hb, param);
  if (!splice) {
    int call = lr_hook_call(c, node, nt_clone_subtree(nt, v->arg), v->name, base, NULL);
    nt_node_set_int(nt, call, "class_recv", 1);   /* (a module is a class value: the receiver is proven one) */
    nt_pass_flag_set(nt, call, NT_PF_EVENT_HOOK);
    int *ids = sp_xmalloc(sizeof(int));
    ids[0] = call;
    lr_span_add(out, ids, 1, NULL, NULL);
    return;
  }
  if (hb < 0) return;   /* an empty hook: nothing to run */
  int clone = nt_clone_subtree(nt, hb);
  if (clone < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  /* (a statement that mixes in several modules fires their hooks in turn,
     the last module's first, before the walk records any: a guard of one may
     ask after another's include, so only a lone module's hook is folded;
     before the parameter's reads become the class's name) */
  int mn; const int *mv = nt_call_args(nt, node, &mn);
  if (mv && mn == 1 && nt_kind(nt, mv[0]) != NK_SplatNode) lr_hook_guard_fold(c, clone, param, v->cls, p);
  InclSubst is = { param, NULL, v->arg, hdr, base };
  incl_subst(c, nt, clone, &is, 1);
  const char *hl = nt_str(nt, dn, "locals");
  char *fr = sp_xstrdup(hl ? hl : "");   /* the hook's frame, then the blocks' it unwraps */
  int *ids = NULL, n = 0, cap = 0, hn = 0;
  const int *hs = nt_kind(nt, clone) == NK_StatementsNode ? nt_arr(nt, clone, "body", &hn) : NULL;
  if (!hs) incl_emit_stmt(nt, clone, &ids, &n, &cap, &fr);
  else {
    int *cp = sp_xmalloc(sizeof(int) * (size_t)(hn + 1));
    memcpy(cp, hs, sizeof(int) * (size_t)hn);
    for (int q = 0; q < hn; q++) incl_emit_stmt(nt, cp[q], &ids, &n, &cap, &fr);
    free(cp);
  }
  incl_detach_shell(nt, clone, ids, n);   /* (the clone's shell, once its statements are the span's) */
  /* a bare Object or Module method among them has the class for self, as
     one written in the body has: the step that gives it ran before the walk */
  for (int q = 0; q < n; q++) incl_give_self(c, nt, ids[q], class_def_key(c, frame));
  lr_span_add(out, ids, n, fr, param);
}

/* Does an event before ev[i] in the statement at e (events from first on)
   take the same name on the same class, as `remove_method :x, :x` does? */
static int lr_event_repeats(const LoadRecord *r, int first, int i, int e) {
  const LrEvent *v = &r->ev[i];
  for (int q = first; q < i; q++)
    if (r->ev[q].stmt == e && r->ev[q].kind == v->kind && r->ev[q].cls == v->cls && r->ev[q].sg == v->sg &&
        strcmp(r->ev[q].name, v->name) == 0) return 1;
  return 0;
}

/* The hook calls for the versions statement list[j] added, spliced after it:
   `C.method_added(:name)`, or `C.__send__(:singleton_method_added, :name)`
   (BasicObject's: a send reaches a top-level def of the name), for each hook
   live on the class at the point just after the statement. The walk reaches
   them next, as the statements after it in the list. The number spliced. */
int elab_fire_after(Compiler *c, int list, int j) {
  LoadRecord *r = c->lrec;
  NodeTable *nt = (NodeTable *)c->nt;
  HostStep *h = elab_walk_host(c);
  int bn = 0;
  if (!h || (!lr_event_hooks(c) && !lr_mix_hooks(c))) return 0;
  const int *st = nt_arr(nt, list, "body", &bn);
  int node = st && j < bn ? st[j] : -1, frame = -1;
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  /* (a statement of the record's: one of a class body in a value is none, and is not recorded ahead of the
     statement it stands in, whose parts the walk has not all passed: lr_nested_body reads their headers) */
  if (e < 0 || r->st[e].node != node) return 0;
  lr_record_upto(r, r->nst);   /* the statement is recorded: the hooks are asked after its versions */
  if (!r->nev || elab_stmt_list(c, node, &frame) != list) return 0;
  /* in a class or module body, or a class builder's block: a class_eval
     block run in a frame of its own (a top-level one) has the caller's self */
  int body = frame >= 0 && (class_def_opens_frame(nt, frame) || nt_kind(nt, frame) == NK_SingletonClassNode ||
                            lr_frame_builder(nt, frame));   /* (a Struct.new / Data.define block too) */
  /* (...and a class_eval block on the body's own class, written in that
     body: its statements are the body's, and self is the class, #10785) */
  int host = frame;
  if (!body && frame >= 0 && nt_kind(nt, frame) == NK_CallNode && is_class_eval_family(nt_str(nt, frame, "name"))) {
    const LrStmt *fs = class_eval_on_body_self(c, frame) ? lr_stmt_of(r, frame) : NULL;
    int up = fs && fs->frame >= 0 ? r->st[fs->frame].node : -1;
    if (up >= 0 && class_def_opens_frame(nt, up)) { body = 1; host = up; }
  }
  int first = r->nev;
  while (first > 0 && r->ev[first - 1].stmt >= e) first--;
  int n = 0;
  int *calls = sp_xmalloc(sizeof(int) * (size_t)(r->nev - first + 1));
  LoadPoint p = { r->st[e].region, e + 1, -1 };
  LrSpans mix = { 0 };
  int dead = 0;   /* a name of the statement raised NameError, which ends it */
  for (int i = first; i < r->nev; i++) {
    LrEvent *v = &r->ev[i];
    if (v->mix) {   /* a mixin's: the module's hook, after the mixin (lr_fire_mixin) */
      if ((body || nt_int(nt, node, "mixin_by_record", 0)) && v->stmt == e && v->node == node)
        lr_fire_mixin(c, v, node, frame, p, &mix);
      continue;
    }
    const char *hook = lr_event_hook((LrKind)v->kind, v->sg);
    const LrDef *d = NULL;
    /* (a run-time site's body method, cn_rt_body, is the compiler's: no hook sees it) */
    int live = body && v->stmt == e && lr_form_leads(nt, node, v->node) && !nt_int(nt, v->node, "rt_body_def", 0) &&
               lr_hook_live(c, v->cls, hook, p, &d);
    /* a visibility word gives the class an entry of its own, and calls the
       hook, only for a method it does not hold itself and whose visibility
       it changes */
    if (live && v->kind == LR_VIS) {
      int was = elab_method_vis_at(c, v->cls, v->name, 0, (LoadPoint){ p.region, e, -1 });
      live = !v->sg && elab_own_method_at(c, v->cls, v->name, p) == ELAB_NO && was >= 0 && was != v->vis;
    }
    /* an undef of a name that is not defined raises NameError, and fires
       nothing: one the record shows undefined already (`undef a` a second
       time) or finds nowhere, unless the core defines it */
    if (live && v->kind == LR_UNDEF) {
      LoadPoint before = { p.region, e, -1 };
      int unsure = 0;
      live = !dead && !lr_event_repeats(r, first, i, e) &&
             lr_search_one(c, v->cls, v->sg, v->name, -1, before, p.region < 0, 0, NULL, 0, &unsure, LR_SHADOW) != LR_STOP &&
             (elab_method_at(c, v->cls, v->name, v->sg, before, NULL) != ELAB_NO || lr_core_method(v->sg, v->name));
      dead |= !live;
    }
    /* a removal takes the class's own entry: it raises NameError, and fires
       nothing, for a name the class does not hold itself (one it inherits,
       one removed or undefined already). One under a condition may be held. */
    if (live && v->kind == LR_REMOVE) {
      int own = lr_own(c, lr_hist(r, v->cls, v->sg, v->name, 0), NULL, (LoadPoint){ p.region, e, -1 }, p.region < 0, 0, NULL);
      live = !dead && !lr_event_repeats(r, first, i, e) && (own == ELAB_YES || own == ELAB_UNKNOWN);
      dead |= !live;
    }
    int recv = live ? lr_hook_recv(c, host) : -2;
    if (recv > -2) {
      int mod = recv >= 0 && is_module_hook_name(hook);
      calls[n] = lr_hook_call(c, node, mod ? -1 : recv, hook, 0, v->name);
      if (mod) {   /* (a class body's call of its own class method: C.m, still a call on self) */
        nt_node_set_ref(nt, calls[n], "receiver", recv);
        nt_node_set_int(nt, calls[n], "self_call", 1);
        nt_set_ignore_visibility(nt, calls[n], 1);
      }
      nt_pass_flag_set(nt, calls[n++], NT_PF_EVENT_HOOK);
    }
  }
  for (int i = first; i < r->nev; i++) free(r->ev[i].name);
  r->nev = first;
  /* the mixins' hooks first (a mixin statement adds no method), then the
     method hooks' calls, each span a scope of its own */
  if (n) lr_span_add(&mix, calls, n, NULL, NULL);
  else free(calls);
  int total = 0;
  for (int k = 0; k < mix.n; k++) total += mix.v[k].n;
  if (total) {
    int at = j + 1;
    int *out = sp_xmalloc(sizeof(int) * (size_t)(bn + total));
    memcpy(out, st, sizeof(int) * (size_t)(j + 1));
    for (int k = 0; k < mix.n; k++) { memcpy(out + at, mix.v[k].ids, sizeof(int) * (size_t)mix.v[k].n); at += mix.v[k].n; }
    memcpy(out + at, st + j + 1, sizeof(int) * (size_t)(bn - j - 1));
    nt_node_set_arr(nt, list, "body", out, bn + total);
    free(out);
    comp_grow_node_arrays(c);
    total = 0;
    for (int k = 0, at2 = j + 1; k < mix.n; k++) {
      int got = host_splice(c, h, frame, list, at2, mix.v[k].n, mix.v[k].locals, mix.v[k].gone);
      comp_grow_node_arrays(c);
      at2 += got; total += got;
    }
  }
  for (int k = 0; k < mix.n; k++) { free(mix.v[k].ids); free(mix.v[k].locals); free(mix.v[k].gone); }
  free(mix.v);
  return total;
}

/* The classes the walk made under a provisional name (elab_rec_open):
   each one's class, the node that carries its name, its header, and the
   name the walk would have given it; by that name in g_prov_names */
static int *g_prov_cls, *g_prov_np, *g_prov_hdr, *g_prov_owner; static char **g_prov_name; static int g_nprov;
static ANameHash g_prov_names;
static int *g_prov_of, g_prov_of_cap;   /* by class: its entry + 1, 0 for a class with its own name */
static void elab_prov_note(Compiler *c, int ci, const char *name, int np, int hdr, int owner) {
  (void)c;
  g_prov_owner = sp_xrealloc(g_prov_owner,
                             sizeof(int) * (size_t)(g_nprov + 1));
  g_prov_owner[g_nprov] = owner;
  g_prov_cls = sp_xrealloc(g_prov_cls, sizeof(int) * (size_t)(g_nprov + 1));
  g_prov_np = sp_xrealloc(g_prov_np, sizeof(int) * (size_t)(g_nprov + 1));
  g_prov_hdr = sp_xrealloc(g_prov_hdr, sizeof(int) * (size_t)(g_nprov + 1));
  g_prov_name = sp_xrealloc(g_prov_name, sizeof(char *) * (size_t)(g_nprov + 1));
  g_prov_cls[g_nprov] = ci; g_prov_np[g_nprov] = np; g_prov_hdr[g_nprov] = hdr; g_prov_name[g_nprov] = sp_xstrdup(name);
  anh_add(&g_prov_names, g_prov_name[g_nprov]);
  if (ci >= g_prov_of_cap) {
    int nc = (ci + 1) * 2;
    g_prov_of = sp_xrealloc(g_prov_of, sizeof(int) * (size_t)nc);
    memset(g_prov_of + g_prov_of_cap, 0, sizeof(int) * (size_t)(nc - g_prov_of_cap));
    g_prov_of_cap = nc;
  }
  g_prov_of[ci] = ++g_nprov;
}
static void elab_prov_drop_derived(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].ruby_name_derived) { free(c->classes[k].ruby_name_cache); c->classes[k].ruby_name_cache = NULL; c->classes[k].ruby_name_derived = 0; }
}
/* The name class k goes by during the walk: the name the walk gave it,
   for a class that walks under a provisional one (a reader that matches
   the names the source writes: class_ruby_name's segments,
   ext_scope_host_callable) */
const char *elab_class_walk_name(const Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses) return NULL;
  return k < g_prov_of_cap && g_prov_of[k] > 0 && g_prov_of[k] <= g_nprov ? g_prov_name[g_prov_of[k] - 1] : c->classes[k].name;
}
/* Does class k walk under a provisional name? Such a class is nested in a
   class or module of the program, so it is never a builtin, whatever its
   leaf (`module Lib::Hash`) */
int elab_class_provisional(const Compiler *c, int k) {
  return k >= 0 && k < c->nclasses && elab_class_walk_name(c, k) != c->classes[k].name;
}
/* The class of name cname a header of owner `owner` (the record's) can
   reopen by its name: a class that goes by its own name, or a provisional
   one the walk gave cname under the same owner (a provisional class goes
   by its leaf, which classes of other owners share); with no owner the
   record holds, any of them. The lowest index, as comp_class_index answers */
static int elab_prov_index(Compiler *c, int cp, const char *cname, int owner, int encl) {
  int ci = -1;
  int rel_path = 0, resolved_owner = owner;
  if (cp >= 0 && nt_kind(c->nt, cp) == NK_ConstantPathNode) {
    int p = nt_ref(c->nt, cp, "parent");
    int hd = p;
    while (hd >= 0 && nt_kind(c->nt, hd) == NK_ConstantPathNode && nt_ref(c->nt, hd, "parent") >= 0)
      hd = nt_ref(c->nt, hd, "parent");
    int abs_anc = p < 0 || (hd >= 0 && nt_kind(c->nt, hd) == NK_ConstantPathNode && nt_ref(c->nt, hd, "parent") < 0);
    rel_path = !abs_anc && p >= 0;
    char path[512] = "", ppath[512] = "";
    const_path_written(c->nt, cp, path, sizeof path);
    if (rel_path) const_path_written(c->nt, p, ppath, sizeof ppath);
    if (rel_path && resolved_owner == LR_UNKNOWN_CLASS && encl >= 0 && encl < c->nclasses &&
        encl != comp_core_class(c, CORE_OBJECT)) {
      int obj = comp_core_class(c, CORE_OBJECT);
      for (int e = encl, d = 0; e >= 0 && e < c->nclasses && e != obj && d < 64;
           e = c->classes[e].enclosing_class, d++) {
        const char *ern = class_ruby_name(c, e);
        if (!ern || !ern[0]) continue;
        char cand[512];
        if (path[0] && snprintf(cand, sizeof cand, "%s::%s", ern, path) < (int)sizeof cand) {
          int hit = comp_class_at_ruby_path(c, cand);
          if (hit >= 0) { ci = hit; break; }
        }
        if (ppath[0] && snprintf(cand, sizeof cand, "%s::%s", ern, ppath) < (int)sizeof cand) {
          int po = comp_class_at_ruby_path(c, cand);
          if (po >= 0) { resolved_owner = po; break; }
        }
      }
    }
    if (ci < 0 && path[0] && (!rel_path || resolved_owner == LR_UNKNOWN_CLASS))
      ci = comp_class_at_ruby_path(c, path);
  }
  if (ci < 0 && !(rel_path && resolved_owner >= 0 && resolved_owner < c->nclasses))
    ci = comp_class_at_ruby_path(c, cname);
  if (ci < 0 && resolved_owner >= 0 && resolved_owner < c->nclasses && comp_class_c_name_exists(c, cname)) {
    for (int k = 0; k < c->nclasses; k++)
      if (c->classes[k].enclosing_class == resolved_owner && c->classes[k].name && sp_streq(c->classes[k].name, cname)) {
        ci = k; break;
      }
  }
  for (int i = anh_find(&g_prov_names, cname); i >= 0; i = g_prov_names.next[i])
    if (sp_streq(g_prov_names.key[i], cname) &&
        (resolved_owner == LR_UNKNOWN_CLASS || g_prov_owner[i] == resolved_owner) &&
        (ci < 0 || g_prov_cls[i] < ci)) ci = g_prov_cls[i];
  return ci;
}
/* The leaves of the classes elab_prov_apply qualified, each once: the
   reads qualify_colliding_reads keys after the walk */
static char **g_qual_leaves; static int g_nqual_leaves;
const char *const *elab_prov_qualified_leaves(int *n) { *n = g_nqual_leaves; return (const char *const *)g_qual_leaves; }
void elab_prov_free_leaves(void) {
  for (int i = 0; i < g_nqual_leaves; i++) free(g_qual_leaves[i]);
  free(g_qual_leaves); g_qual_leaves = NULL; g_nqual_leaves = 0;
}
/* Does the walk hold a class under a provisional name yet? (a read's key
   is then the class the record finds for it: read_key_name) */
int elab_prov_any(void) { return g_nprov > 0; }
static int elab_prov_of(int k) { return k >= 0 && k < g_prov_of_cap && g_prov_of[k] > 0; }
/* A qualified name the program's own class already has takes a leading
   underscore (the salt), and the leaf is no key for it. When a top-level
   class or module of the program has the leaf too, either name would
   merge two classes: refused. (Asked only where the name is taken: the
   headers are looked through for the top-level one's.) */
static void elab_prov_refuse_salted(Compiler *c, int i, const char *qn) {
  const NodeTable *nt = c->nt;
  const char *leaf = g_prov_np[i] >= 0 ? nt_str(nt, g_prov_np[i], "name") : NULL;
  int top = -1;   /* (the provisional classes go by their leaves here too) */
  for (int k = 0; leaf && k < c->nclasses && top < 0; k++)
    if (!elab_prov_of(k) && c->classes[k].name && sp_streq(c->classes[k].name, leaf)) top = k;
  if (top < 0) return;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++)
    NT_FOREACH_KIND(nt, dk[dh], id) {
      if (!(class_def_is_class(nt, id) || class_def_is_module(nt, id)) || elab_header_class(c, id, NULL, NULL) != top) continue;
      char msg[768];
      snprintf(msg, sizeof msg, "a class or module named %s under a module path takes the "
               "internal name %s, which the program's own class %s already has, and a "
               "top-level %s is defined too; rename one of them", leaf, qn, qn, leaf);
      unsupported_feature(c, g_prov_hdr[i], msg);
      return;
    }
}
/* After the walk: each provisional class takes its name. Every one takes
   its leaf first, so that the Ruby paths the rule reads are built of the
   leaves; then the rule (qc_rule_qualifies) decides which are qualified,
   and those take the name built from their owner's final path, parents
   first (the classes were made in that order), with a leading underscore
   for each time the name is another class's. The headers' qc_name follows
   the class. */
void elab_prov_apply(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  elab_prov_drop_derived(c);
  if (!g_nprov) return;
  for (int i = 0; i < g_nprov; i++) {
    const char *leaf = g_prov_np[i] >= 0 ? nt_str(nt, g_prov_np[i], "name") : NULL;
    comp_class_rename(c, g_prov_cls[i], leaf ? leaf : g_prov_name[i]);
  }
  comp_class_relink(c);
  elab_prov_drop_derived(c);
  char **keys = elab_const_key_map(c);
  qc_rule_prepare(c, keys);
  unsigned char *q = sp_xcalloc((size_t)g_nprov + 1, 1);
  for (int i = 0; i < g_nprov; i++) {
    q[i] = (unsigned char)qc_rule_qualifies(c, g_prov_hdr[i], g_prov_cls[i]);
  }
  qc_rule_release();
  for (int i = 0; i < nt->count; i++) free(keys[i]);
  free(keys);
  ANameHash done = { 0 };   /* the names given here */
  unsigned char *qcls = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int i = 0; i < g_nprov; i++) {
    int ci = g_prov_cls[i], np = g_prov_np[i];
    if (!q[i]) continue;
    char out[600], rb[600];
    for (int salt = 0; ; salt++) {
      scope_qualified_name(c, g_prov_hdr[i], np, salt, out, sizeof out, rb, sizeof rb);
      int o = -1;
      if (comp_class_c_name_exists(c, out)) {
        for (int k = 0; k < c->nclasses; k++)
          if (c->classes[k].name && sp_streq(c->classes[k].name, out)) { o = k; break; }
      }
      if (salt == 0 && o >= 0 && o != ci && !elab_prov_of(o) && !anh_has(&done, out))
        elab_prov_refuse_salted(c, i, out);
      if (!((o >= 0 && o != ci) || anh_has(&done, out)) || salt > 8) break;
    }
    {
      const char *lf = np >= 0 ? nt_str(nt, np, "name") : NULL;
      int seen = 0;
      for (int j = 0; lf && j < g_nqual_leaves && !seen; j++) seen = sp_streq(g_qual_leaves[j], lf);
      if (lf && !seen) {
        g_qual_leaves = sp_xrealloc(g_qual_leaves,
                                    sizeof(char *) * (size_t)(g_nqual_leaves + 1));
        g_qual_leaves[g_nqual_leaves++] = sp_xstrdup(lf);
      }
    }
    comp_class_rename(c, ci, out);
    qcls[ci] = 1;
    anh_add(&done, c->classes[ci].name);
    nt_node_set_str(nt, np, "qc_name", out);
    free(c->classes[ci].ruby_name_cache);
    c->classes[ci].ruby_name_cache = sp_xstrdup(rb);
    c->classes[ci].ruby_name_derived = 0;
    comp_class_path_moved();
  }
  comp_class_relink(c);
  anh_free(&done);
  free(q);
  elab_prov_drop_derived(c);
  /* every header and builder of a qualified class carries its name
     (qc_name), for the readers after the walk (qualify_colliding_reads) */
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_ClassNode && k != NK_ModuleNode && k != NK_ConstantWriteNode && k != NK_ConstantPathWriteNode) continue;
    int ci = elab_header_class(c, id, NULL, NULL);
    if (ci < 0 || ci >= c->nclasses || !qcls[ci] || !c->classes[ci].name) continue;
    int np = nt_is_class_or_mod_kind(k) ? nt_ref(nt, id, "constant_path")
           : k == NK_ConstantPathWriteNode ? nt_ref(nt, id, "target") : id;
    if (np >= 0 && !sp_streq(nt_str(nt, np, "qc_name") ? nt_str(nt, np, "qc_name") : "", c->classes[ci].name))
      nt_node_set_str(nt, np, "qc_name", c->classes[ci].name);
  }
  free(qcls);
  anh_free(&g_prov_names); memset(&g_prov_names, 0, sizeof g_prov_names);
  for (int i = 0; i < g_nprov; i++) { free(g_prov_name[i]); if (g_prov_cls[i] < g_prov_of_cap) g_prov_of[g_prov_cls[i]] = 0; }
  g_nprov = 0;
}
/* The class the class or module header at node opens, as registration
   holds it under cname (the walk's spelling; rname, the Ruby path of a
   qualified one, NULL for the name as written): a new one, made here, whose
   body encl's encloses -- or, for `class A::B`, the class A names
   wherever the header stands, and for `class ::B` none -- else the class
   of that name it reopens, whose definition becomes this opening when it
   is the first to declare a superclass. The node -> class map answers it
   from here on (elab_header_opened); a header with no name opens none,
   and its body stays encl's. */
int elab_rec_open(Compiler *c, int node, int cp, const char *cname, const char *rname, int encl) {
  if (!cname) { elab_header_opened(c, node, -1, 0); return encl; }
  /* the class the header's entity holds (elab_header_entity): the one it
     reopens, or none for a new one; where the record does not know (an
     alias, a write that may not have run), the class of its name */
  const LrHeader *h = c->lrec && c->lrec->walk ? lr_header(c->lrec, node, 0) : NULL;
  /* (nested: the entity's owner, as the record holds it, is a class or
     module other than Object) */
  int nested_hdr = h && h->owner >= 0 && h->owner < c->nclasses && h->owner != comp_core_class(c, CORE_OBJECT);
  int hown = h ? h->owner : LR_UNKNOWN_CLASS;
  /* (an owner the record holds where it knows the header's entity; where
     it does not, a body the load phase never places, as a lambda's, its
     owner is no filter) */
  int fown = h && h->want == LR_NEW ? hown : LR_UNKNOWN_CLASS;
  /* a nested header the record says opens a new class makes one: during
     the walk its leaf can be another class's name (`class NS::Base`
     beside a top-level Base). A top-level one may still reopen the class
     of its name, which an opening the record has no point for (a proc's
     `class Foo` under the load graph) made */
  int ci = h && h->want >= 0 && h->want < c->nclasses ? h->want
         : h && h->want == LR_NEW && (nested_hdr || elab_prov_index(c, cp, cname, fown, encl) < 0) ? -1
         /* (a builtin's reopening at the top level: never a nested class
            that goes by the builtin's leaf during the walk) */
         : h && h->want == LR_BUILTIN ? comp_builtin_class_named(c, cname)
         : elab_prov_index(c, cp, cname, fown, encl);
  int made = ci < 0;
  if (made) {
    /* a nested class (the entity's owner, as the record holds it, is a
       class or module other than Object), or one the walk named by a
       qualified path, walks under a provisional name of its own:
       elab_prov_apply names it after the walk, by the rule */
    if ((rname && strstr(cname, "__")) || nested_hdr) {
      char prov[700]; snprintf(prov, sizeof prov, "%s_qcp%d", cname, c->nclasses);
      comp_class_new(c, prov, node);
      elab_prov_note(c, c->nclasses - 1, cname, cp >= 0 ? cp : node, node, hown);
    }
    else comp_class_new(c, cname, node);
    ci = c->nclasses - 1;
    c->classes[ci].enclosing_class = encl; comp_class_path_moved_at(ci);
    /* a qualified name comes with the Ruby path the walk resolved the
       header to (`AP = P; class AP::Foo` is P::Foo: walk_class_c_name) */
    const char *qrn = rname;
    if (qrn) { c->classes[ci].ruby_name_cache = sp_xstrdup(qrn); comp_class_path_moved_at(ci); }
    /* `class A::B`: A encloses B wherever it is written. The leaf is the
       header's as written: a `__` in it is the program's own, not the
       nesting mark the walk strips */
    int path = cp >= 0 && (nt_kind(c->nt, cp) == NK_ConstantPathNode || nt_kind(c->nt, cp) == NK_ConstantPathTargetNode);
    int par = path ? nt_ref(c->nt, cp, "parent") : -1;
    if (par >= 0 && (nt_is_const_ref_kind(nt_kind(c->nt, par)))) {
      header_parent_encloses(c, par, ci, cname, qrn != NULL);
    }
    /* `class ::B` (`::B = Class.new do ... end`) names B at the top level
       wherever it is written: no module encloses it, and its name is B */
    else if (par < 0 && path) {
      c->classes[ci].enclosing_class = -1; comp_class_path_moved_at(ci);
    }
    /* (a class inside another is not the builtin of its leaf's name) */
    if (c->classes[ci].enclosing_class >= 0) comp_class_nested(c, ci, c->classes[ci].enclosing_class);
  }
  /* A class can be opened bare first (no superclass -- e.g. just to hold a
     nested class) and reopened later with `< Super`. The parent link is read
     from def_node's "superclass" ref, so prefer the opening that declares one;
     otherwise the superclass is lost and a subclass's overrides aren't
     dispatched against the right ancestor chain (matz/spinel#1477). A
     class builder's definition stays when the header names Object: the
     builder's call states the superclass (none means Object), so that header
     only reopens the class and the builder is still how the class is made
     (the path write the presence logic reads). Any other superclass is a
     superclass mismatch in CRuby (TypeError), and so is a class header over
     a module builder; neither is raised here, and the header takes the
     definition as it did. */
  else if (class_def_super(c->nt, node) >= 0 && c->classes[ci].def_node >= 0 &&
           class_def_super(c->nt, c->classes[ci].def_node) < 0 &&
           (class_def_builder(c->nt, c->classes[ci].def_node) < 0 ||
            !class_def_is_class(c->nt, c->classes[ci].def_node) ||
            !elab_names_object(c->nt, class_def_super(c->nt, node))))
    {
      comp_class_set_def(c, ci, node);
      /* (the record class of a class is of its definition: elab_record_class_of; a call's kept point read the
         definition too: lr_chain_open) */
      if (c->lrec) { free(c->lrec->rclass); c->lrec->rclass = NULL; c->lrec->callpt.made = 0; }
    }
  elab_header_opened(c, node, ci, made);
  if (made) lr_fire_inherited(c, node);
  return ci;
}

/* What a class builder's call makes (EB_*), noted where the builders are
   lowered, ahead of the walk (desugar_class_new_blocks): the node -> class
   map holds it beside the headers, for the walk and the call plan to read.
   A builder whose class the program cannot have (one built from a
   superclass only the run time holds) is noted at its call and at the
   constant write holding it. A copy of such a node (a clone: a module's
   method copied into each class that includes it) answers as the node it
   copies (nt_clone_source), along a chain of up to 64 copies. */
void elab_builder_note(Compiler *c, int node, int kind, int site_def) {
  LrHeader *h = lr_header(lr_get(c), node, 1);
  h->builder = (unsigned char)kind;
  h->site_def = site_def;
}
static const LrHeader *lr_builder_header(const Compiler *c, int node) {
  for (int depth = 0; c->lrec && node >= 0 && depth < 64; depth++) {
    const LrHeader *h = lr_header(c->lrec, node, 0);
    if (h) return h;
    int o = nt_clone_source(c->nt, node);
    if (o < 0) break;
    node = o;
  }
  return NULL;
}
int elab_builder_kind(const Compiler *c, int node) {
  const LrHeader *h = lr_builder_header(c, node);
  return h ? h->builder : EB_NONE;
}
int elab_builder_site(const Compiler *c, int node) {
  const LrHeader *h = lr_builder_header(c, node);
  return h ? h->site_def : -1;
}

/* Header map entry h now keys `node`: moved to that node's bucket */
static void lr_header_rekey(LoadRecord *r, LrHeader *h, int node) {
  int i = (int)(h - r->hdr), *p = &r->hdr_head[(unsigned)h->node % LR_BUCKETS];
  while (*p != i) p = &r->hdr[*p].next;
  *p = h->next;
  h->node = node;
  h->next = r->hdr_head[(unsigned)node % LR_BUCKETS];
  r->hdr_head[(unsigned)node % LR_BUCKETS] = i;
}

/* Exchange the contents of nodes a and b (nt_swap_nodes), and with them
   what the record keeps by node: a header's or a builder's entry in the
   node -> class map, a source constant write, a def's method scope. A pass
   that numbers a new node ahead of an existing one swaps through here, so
   a fact noted of the existing node follows it to its new number. */
void elab_swap_nodes(Compiler *c, int a, int b) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (a < 0 || b < 0 || a >= nt->count || b >= nt->count || a == b) return;
  nt_swap_nodes(nt, a, b);
  LoadRecord *r = c->lrec;
  if (!r) return;
  LrHeader *ha = lr_header(r, a, 0), *hb = lr_header(r, b, 0);
  if (ha) lr_header_rekey(r, ha, b);
  if (hb) lr_header_rekey(r, hb, a);
  for (int i = 0; i < r->nsrcw; i++)
    r->srcw[i].node = r->srcw[i].node == a ? b : r->srcw[i].node == b ? a : r->srcw[i].node;
  int sa = lr_def_scope(r, a), sb = lr_def_scope(r, b);
  if (sa || sb) { elab_def_scope(c, a, sb); elab_def_scope(c, b, sa); }
}

int elab_const_at(Compiler *c, int node, const char *name, LoadPoint p, const LrDef **out) {
  if (out) *out = NULL;
  const char *nm = node >= 0 ? nt_str(c->nt, node, "name") : NULL, *ky = node >= 0 ? nt_const_key(c->nt, node) : NULL;
  /* (the name the node carries, or its key: the record has the name written) */
  if (name && ((nm && sp_streq(name, nm)) || (ky && sp_streq(name, ky)))) name = lr_written_name(c->nt, node);
  if (p.region < 0) p = elab_point_of(c, node);
  if (!c->lrec || !lr_ready(c, p)) return ELAB_UNKNOWN;
  return lr_root_read(c->nt, node) ? lr_const_in(c, LR_MAIN, name, p, p.region < 0, 1, out, 0, LR_KEY_CONST)
                                 : lr_const_at(c, node, name, p, out, LR_KEY_CONST);
}

/* The constant name a node that writes a constant writes: a write of any
   form, a multiple assignment's target, a class or module header; NULL
   for any other node */
static const char *lr_const_written(const NodeTable *nt, int id) {
  switch (nt_kind(nt, id)) {
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
      return lr_written_name(nt, id);
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode: {
      int t = nt_ref(nt, id, "target");
      return t >= 0 ? lr_written_name(nt, t) : NULL;
    }
    case NK_ClassNode: case NK_ModuleNode: {
      int cp = nt_ref(nt, id, "constant_path");
      return cp >= 0 ? lr_written_name(nt, cp) : NULL;
    }
    default: return NULL;
  }
}

/* The node kinds that write a constant (lr_const_written) */
const NodeKind *elab_const_write_kinds(int *n) {
  static const NodeKind kinds[] = {
    NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode,
    NK_ConstantTargetNode, NK_ConstantPathTargetNode, NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
    NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode, NK_ClassNode, NK_ModuleNode
  };
  *n = (int)(sizeof kinds / sizeof kinds[0]);
  return kinds;
}

/* The constant writes the program's source has, by node and name, taken
   before any pass runs: a pass before the walk may drop one or rewrite it
   into something else (desugar_constant_path_self_alias drops
   `A::B::C = remove_const(:C)`), and the record, which sees only the tree
   the walk reaches, must then not take the name for one nothing writes
   (lr_const_seen). */
void elab_note_const_writes(Compiler *c) {
  LoadRecord *r = lr_get(c);
  const NodeTable *nt = c->nt;
  int nk = 0, cap = 0;
  const NodeKind *kinds = elab_const_write_kinds(&nk);
  for (int k = 0; k < nk; k++) {
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, kinds[k], &n);
    for (int i = 0; i < n; i++) {
      const char *nm = lr_const_written(nt, v[i]);
      if (!nm) continue;
      SP_VEC_ENSURE(r->srcw, cap, r->nsrcw + 1, 64);
      r->srcw[r->nsrcw].node = v[i];
      r->srcw[r->nsrcw].name = sp_xstrdup(nm);
      r->nsrcw++;
    }
  }
}

/* A constant write a form of the walk splices in place of the statement it
   stands for (a table loop's `const_set`, ct_table_loop_form): one of the
   source's writes from now on, as the statement it replaces was the
   program's, so a constant it writes is not taken for one bound once
   (lr_const_final) by a later write alone (#10791). */
void elab_note_spliced_const_write(Compiler *c, int node) {
  LoadRecord *r = c->lrec;
  const char *nm = r ? lr_const_written(c->nt, node) : NULL;
  if (!nm) return;
  r->srcw = sp_xrealloc(r->srcw, sizeof *r->srcw * (size_t)(r->nsrcw + 1));
  r->srcw[r->nsrcw].node = node;
  r->srcw[r->nsrcw].name = sp_xstrdup(nm);
  r->nsrcw++;
  r->fin_of.builds = -1;   /* (the final index is made again at the next ask) */
}

/* The path a constant write w names its class by (`A::X = 1`, `class
   A::X`): the ConstantPath whose parent is that class; -1 where w writes
   the bare name, in the class whose body is its lexical scope */
static int lr_write_path(const NodeTable *nt, int w) {
  NodeKind k = nt_kind(nt, w);
  int p = k == NK_ConstantPathTargetNode ? w
        : nt_is_class_or_mod_kind(k) ? nt_ref(nt, w, "constant_path")
        : k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
          k == NK_ConstantPathOperatorWriteNode ? nt_ref(nt, w, "target") : -1;
  return p >= 0 && (p == w || nt_kind(nt, p) == NK_ConstantPathNode) ? p : -1;
}

/* May constant cp (a header's name, a path's parent) hold Object? Where it
   is no constant, is Object's name, or is a name a write other than a
   header gives (`O = Object; class O`) */
static int lr_may_name_object(const LoadRecord *r, const NodeTable *nt, int cp) {
  NodeKind k = cp >= 0 ? nt_kind(nt, cp) : NK_NONE;
  const char *leaf = nt_is_const_ref_kind(k) ? lr_written_name(nt, cp) : NULL;
  return !leaf || is_object_class_name(leaf) || lr_srcw_next(r, nt, leaf, -1, 1) >= 0;
}

/* Literal constant name written by a const_set (or autoload with `unheld`)
   CallNode, including through a literal send chain; NULL for any other call
   or a computed constant name. */
static const char *lr_call_const_name(const NodeTable *nt, int id, int unheld) {
  if (nt_kind(nt, id) != NK_CallNode) return NULL;
  int u = 0, an = 0;
  const char *m = call_sent_name(nt, id, &u);
  if (!m || (!is_const_set_name(m) && !(unheld && is_autoload_name(m)))) return NULL;
  const int *av = call_args(nt, id, &an);
  for (int j = 0; j < u; j++) {
    NodeKind k = nt_kind(nt, av[j]);
    if (k == NK_SplatNode || k == NK_ForwardingArgumentsNode) return NULL;
  }
  return u < an ? vis_arg_name(nt, av[u]) : NULL;
}

static void lr_cs_calls_ensure(LoadRecord *r, const NodeTable *nt) {
  if (r->cs_built && r->cs_ver == nt->version && r->cs_edits == nt->edits) return;
  r->ncs_calls = 0;
  int n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    if (!lr_call_const_name(nt, v[i], 0)) continue;
    SP_VEC_ENSURE(r->cs_calls, r->ccs_calls, r->ncs_calls + 1, 8);
    r->cs_calls[r->ncs_calls++] = v[i];
  }
  r->cs_ver = nt->version;
  r->cs_edits = nt->edits;
  r->cs_built = 1;
}

/* Does any unlowered literal const_set CallNode in the tree write `name`?
   With `top`, only where the receiver may be Object: an explicit receiver
   lr_may_name_object accepts (including any non-constant expression such as a
   hook parameter `base`), or an implicit/self receiver outside a non-Object
   class/module body (including inside a method or block, where `self` may be
   Object via a mixin). */
static int lr_call_writes_const_in_tree(LoadRecord *r, const NodeTable *nt, const int *par,
                                        const char *name, int top) {
  lr_cs_calls_ensure(r, nt);
  for (int i = 0; i < r->ncs_calls; i++) {
    int id = r->cs_calls[i];
    const char *cn = lr_call_const_name(nt, id, 0);
    if (!cn || !sp_streq(cn, name)) continue;
    if (!top) return 1;
    int rv = nt_ref(nt, id, "receiver");
    if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) {
      if (lr_may_name_object(r, nt, rv)) return 1;
      continue;
    }
    int in_call = 0, body_hdr = -1;
    for (int a = par[id], from = id; a >= 0; from = a, a = par[a]) {
      NodeKind ak = nt_kind(nt, a);
      if (nt_is_callable_kind(ak)) { in_call = 1; break; }
      if (nt_is_module_body_kind(ak) && nt_ref(nt, a, "body") == from) { body_hdr = a; break; }
    }
    if (in_call || body_hdr < 0 ||
        (nt_kind(nt, body_hdr) != NK_SingletonClassNode &&
         lr_may_name_object(r, nt, nt_ref(nt, body_hdr, "constant_path"))))
      return 1;
  }
  return 0;
}

/* Does the program's source write constant `name` (a write of any form, a
   class or module header, or an unlowered literal const_set;
   elab_note_const_writes)? With `top`, only where
   a lookup from the top level finds it: in Object, or a class the source
   does not tell apart from it. A write in the body of a header that names
   another class (lr_may_name_object), in a singleton class's body, or by a
   path whose parent is such a class, is that class's; one at a file's top
   level, in a method or a block there (a block keeps the lexical scope it
   is written in), or by `::X`, is Object's. A `rescue` naming a builtin
   exception class may name the program's own then (prog_note_rescues). */
int elab_source_writes_const(Compiler *c, const char *name, int top) {
  LoadRecord *r = lr_get(c);
  const NodeTable *nt = c->nt;
  const int *par = top ? comp_parent_map(c) : NULL;
  for (int i = lr_srcw_next(r, nt, name, -1, 0); i >= 0; i = lr_srcw_next(r, nt, name, i, 0)) {
    int w = r->srcw[i].node, p = top ? lr_write_path(nt, w) : -1, in_top = 1;
    if (p >= 0) in_top = nt_ref(nt, p, "parent") < 0 || lr_may_name_object(r, nt, nt_ref(nt, p, "parent"));
    else if (top) {
      int a = elab_lexical_header(nt, par, w);
      in_top = a < 0 || (nt_kind(nt, a) != NK_SingletonClassNode && lr_may_name_object(r, nt, nt_ref(nt, a, "constant_path")));
    }
    if (in_top) return 1;
  }
  return lr_call_writes_const_in_tree(r, nt, par, name, top);
}

/* Does the source give `name` a value that no constant spells: a write other than a header whose value is not a
   constant (`E = PKeyError`: that constant's own writes asked in turn, to a bound), nor `Class.new` or
   `Class.new(C)` of one? A class made of constants alone is below the classes the program names, so below
   LoadError only where the program spells it. */
static int lr_src_opaque(LoadRecord *r, const NodeTable *nt, const char *name, int depth) {
  if (depth <= 0) return 1;
  if (lr_call_writes_const_in_tree(r, nt, NULL, name, 0)) return 1;
  for (int i = lr_srcw_next(r, nt, name, -1, 1); i >= 0; i = lr_srcw_next(r, nt, name, i, 1)) {
    int w = r->srcw[i].node;
    NodeKind wk = nt_kind(nt, w);
    int v = wk == NK_ConstantWriteNode || wk == NK_ConstantPathWriteNode ? nt_ref(nt, w, "value") : -1;
    if (v >= 0 && nt_kind(nt, v) == NK_CallNode && is_new_name(nt_str(nt, v, "name"))) {
      int rc = nt_ref(nt, v, "receiver"), ac = 0;
      const int *av = call_args(nt, v, &ac);
      if (rc < 0 || nt_kind(nt, rc) != NK_ConstantReadNode || !is_class_const_name(nt_str(nt, rc, "name")) || ac > 1) return 1;
      v = ac ? av[0] : -1;
      if (!ac) continue;
    }
    NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
    if (!nt_is_const_ref_kind(vk)) return 1;
    /* (a value spelled with the name itself, `CipherError =
       ::OpenSSL::Cipher::CipherError`, names one of the writes asked here) */
    const char *vn = nt_str(nt, v, "name");
    if (vn && sp_streq(vn, name)) continue;
    if (lr_src_opaque(r, nt, vn, depth - 1)) return 1;
  }
  return 0;
}
/* See analyze.h. */
int elab_source_const_opaque(Compiler *c, const char *name) {
  return lr_src_opaque(lr_get(c), c->nt, name, 8);
}

/* See analyze.h. */
int elab_source_values_const(Compiler *c, const char *name) {
  LoadRecord *r = lr_get(c);
  return lr_srcw_next(r, c->nt, name, -1, 1) >= 0 || lr_call_writes_const_in_tree(r, c->nt, NULL, name, 0);
}

/* May the program write a constant, one already held included, under a
   name its source does not spell: by a non-literal const_set or an eval of
   a String (also through a send), or by a send of a computed name carrying
   enough arguments (or a splat/`...`) to reach const_set/autoload? Literal
   const_set/autoload names are accounted for per name instead (in
   elab_source_writes_const and lr_final_index). With `unheld`, also where it
   defines one only while the name holds nothing: by a non-literal autoload,
   or in a const_missing it defines. Read from the tree as it stands (the
   caller keeps the answer). */
int elab_consts_by_value(Compiler *c, int unheld) {
  const NodeTable *nt = c->nt;
  int hit = 0, n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; !hit && i < n; i++) {
    int u = 0, an = 0;
    const char *m = call_sent_name(nt, v[i], &u);
    const int *av = call_args(nt, v[i], &an);
    if (!m) {
      /* A computed send with fewer than 2 forwarded arguments (and no splat
         or `...`) cannot call const_set(name, val) or autoload(name, path);
         nor does Spinel's dynamic send dispatch to code-eval forms (same
         bound as lr_marshal_load and lr_send_names_nothing). */
      int splat = 0;
      for (int j = 0; !splat && j < an; j++) {
        NodeKind k = nt_kind(nt, av[j]);
        splat = k == NK_SplatNode || k == NK_ForwardingArgumentsNode;
      }
      hit = splat || an - u >= 2;
    } else if (is_const_set_name(m) || (unheld && is_autoload_name(m))) {
      hit = lr_call_const_name(nt, v[i], unheld) == NULL;
    } else if (is_code_eval_name(m)) {
      int splat = 0;
      for (int j = 0; !splat && j < u; j++) {
        NodeKind k = nt_kind(nt, av[j]);
        splat = k == NK_SplatNode || k == NK_ForwardingArgumentsNode;
      }
      hit = splat || an > u;
    }
  }
  v = unheld ? nt_nodes_of_kind(nt, NK_DefNode, &n) : NULL;
  for (int i = 0; !hit && v && i < n; i++) hit = is_const_missing_name(nt_str(nt, v[i], "name"));
  return hit;
}

static struct LrFinal *lr_final(LoadRecord *r, const char *name, int make) {
  unsigned b = lr_hash(0, 1, name);
  for (int k = r->fin_head[b]; k >= 0; k = r->fin[k].next)
    if (sp_streq(r->fin[k].name, name)) return &r->fin[k];
  if (!make) return NULL;
  r->fin = lr_grow(r->fin, &r->cfin, r->nfin, sizeof *r->fin);
  int k = r->nfin++;
  r->fin[k] = (struct LrFinal){ .name = name, .next = r->fin_head[b] };
  r->fin_head[b] = k;
  return &r->fin[k];
}

/* The facts lr_const_seen and lr_const_final read, of every written name
   at once: one pass over the source's writes, the tree's writes and its
   calls, kept while the tree, the recorded statements and the histories
   stand. Asked per constant, a scan per name was quadratic in the
   program's constants. */
static void lr_final_index(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (r->fin_head && r->fin_of.builds == r->builds && r->fin_of.entries == r->nentries && r->fin_of.nst == r->nst &&
      r->fin_of.at == r->at && r->fin_of.ver == nt->version && r->fin_of.edits == nt->edits) return;
  if (!r->fin_head) r->fin_head = sp_xmalloc(sizeof(int) * LR_BUCKETS);
  for (int b = 0; b < LR_BUCKETS; b++) r->fin_head[b] = -1;
  r->nfin = 0;
  r->fin_calls = 0;
  /* a write the source has that a pass since renamed or dropped */
  for (int i = 0; i < r->nsrcw; i++) {
    struct LrFinal *f = lr_final(r, r->srcw[i].name, 1);
    NodeKind wk = nt_kind(nt, r->srcw[i].node);
    if (nt_is_class_or_mod_kind(wk)) f->headers++;
    else f->writes++;
    const char *now = lr_const_written(nt, r->srcw[i].node);
    if (!now || !sp_streq(now, r->srcw[i].name)) f->unseen = 1;
  }
  /* a write the record does not order */
  const int *par = comp_parent_map(c);
  int nk = 0;
  const NodeKind *kinds = elab_const_write_kinds(&nk);
  for (int k = 0; k < nk; k++) {
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, kinds[k], &n);
    for (int i = 0; i < n; i++) {
      const char *nm = lr_const_written(nt, v[i]);
      if (!nm) continue;
      struct LrFinal *f = lr_final(r, nm, 1);
      if (kinds[k] != NK_ConstantWriteNode && kinds[k] != NK_ConstantOrWriteNode &&
          !nt_is_class_or_mod_kind(kinds[k])) { f->unseen = 1; continue; }
      int top = v[i];
      for (int a = par[v[i]]; a >= 0; top = a, a = par[a]) {
        NodeKind ak = nt_kind(nt, a);
        if (nt_is_callable_kind(ak)) f->unseen = 1;
      }
      int e = top < r->n ? r->at[top] : -1;   /* the file's root's statement */
      if (e < 0 || r->st[e].region != 0) f->unseen = 1;
    }
  }
  /* a remove_const, a literal const_set/autoload (not ordered by the record),
     and a send of a name the record cannot read */
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    int ac = 0, a = 0;
    const int *av = call_args(nt, n, &ac);
    const char *m = call_sent_name(nt, n, &a);
    if (!m) { r->fin_calls = 1; continue; }
    if (is_const_set_name(m) || is_autoload_name(m)) {
      const char *k = lr_call_const_name(nt, n, 1);
      if (k) {
        struct LrFinal *f = lr_final(r, k, 1);
        f->unseen = 1;
        if (is_const_set_name(m)) f->writes++;
      }
      continue;
    }
    if (!is_remove_const_name(m)) continue;
    const char *k = a < ac ? vis_arg_name(nt, av[a]) : NULL;
    if (k) lr_final(r, k, 1)->removed = 1;
    else r->fin_calls = 1;
  }
  r->fin_of.builds = r->builds; r->fin_of.entries = r->nentries; r->fin_of.nst = r->nst;
  r->fin_of.at = r->at; r->fin_of.ver = nt->version; r->fin_of.edits = nt->edits;
}
static const struct LrFinal *lr_final_of(Compiler *c, const char *name) {
  lr_final_index(c);
  return lr_final(c->lrec, name, 0);
}

/* Does the record see every write of constant `name` there can be? Not
   when the program runs code it cannot follow (elab_runs_unseen), loads a
   C extension, or may make a constant by a name it computes, a held one or
   not (elab_consts_by_value); nor when a write the program's source has is
   gone or rewritten by a pass before the walk (elab_note_const_writes);
   nor when a write of the name is one it does not record: a path or
   operator write, a multiple assignment's target, or a write or header in
   a method body, a lambda or a block, which may run before any point, or
   in a file region 0 has not entered (yet, while the walk records: a file
   a later load enters, or one in a region of its own, whose points the
   record cannot order). */
static int lr_const_seen(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (!r->consts) r->consts = elab_runs_unseen(c) || nt->has_cext_decls || elab_consts_by_value(c, 1) ? 2 : 1;
  if (r->consts == 2) return 0;
  const struct LrFinal *f = lr_final_of(c, name);
  return !(f && f->unseen);
}

/* May the constants of class cls (LR_MAIN: Object's) or of an ancestor
   include a builtin's own (a builtin class or module that has constants:
   File's Stat, Process's Status), which the record does not hold? */
static int lr_builtin_consts(Compiler *c, int cls) {
  for (int k = cls, g = 0; g < lr_chain_bound(c); g++) {
    if (k == LR_MAIN) return 0;
    if (k < 0 || k >= c->nclasses) return 1;
    const char *nm = c->classes[k].name;
    if ((is_builtin_class_name(nm) || is_builtin_module_name(nm) || is_builtin_exception_name(nm) ||
         is_toplevel_const_name(nm)) && !is_constless_builtin_name(nm)) return 1;
    /* a superclass the record does not know: a builtin without constants
       of its own (StandardError) adds none, any other may */
    LrClass *kc = lr_class(c->lrec, k);
    if (kc && kc->has_sup && lr_later(c, &kc->sup, kc->sup_ref) < 0) {
      NodeKind sk = nt_kind(c->nt, kc->sup_ref);
      return !((nt_is_const_ref_kind(sk)) &&
               is_constless_builtin_name(lr_written_name(c->nt, kc->sup_ref)));
    }
    k = lr_super(c, k);
    if (k == LR_UNKNOWN_CLASS) return 0;
  }
  return 1;
}

/* What constant reference ref names, read where statement node `site`
   stands (its point and lexical scopes): ELAB_YES with *cls its class
   (LR_UNKNOWN_CLASS when it holds none the record knows), ELAB_NO, or
   ELAB_UNKNOWN; on ELAB_NO, *miss is the name that names nothing (ref's
   or a parent's) and *owner the class it was looked up in. */
static int lr_ref_at(Compiler *c, int ref, int site, int *cls, const char **miss, int *owner) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = c->lrec;
  NodeKind k = ref >= 0 ? nt_kind(nt, ref) : NK_NilNode;
  const char *nm = nt_is_const_ref_kind(k) ? lr_written_name(nt, ref) : NULL;
  LoadPoint p = elab_point_of(c, site);
  int e = site >= 0 && site < r->n ? r->at[site] : -1, in = LR_MAIN, o, scoped = 0;
  const LrDef *d = NULL;
  *cls = LR_UNKNOWN_CLASS;
  if (!nm || e < 0) return ELAB_UNKNOWN;
  if (k == NK_ConstantReadNode && !lr_root_read(nt, ref)) {
    /* a lexical scope that is a builtin's reopening holds its constants */
    for (int g = r->st[e].frame; g >= 0; g = r->st[g].frame) {
      NodeKind gk = nt_kind(nt, r->st[g].node);
      if (!nt_is_class_or_mod_kind(gk)) continue;
      int ci = elab_header_class(c, r->st[g].node, NULL, NULL);
      if (in == LR_MAIN) in = ci;
      if (ci < 0 || lr_builtin_consts(c, ci)) return ELAB_UNKNOWN;
    }
    o = lr_const_at(c, site, nm, p, &d, LR_KEY_CONST);
  }
  else {
    int par = k == NK_ConstantPathNode ? nt_ref(nt, ref, "parent") : -1;
    if (par >= 0) {
      o = lr_ref_at(c, par, site, &in, miss, owner);
      if (o != ELAB_YES) return o;
      if (in < 0 || lr_builtin_consts(c, in)) return ELAB_UNKNOWN;
      scoped = 1;
    }
    o = lr_const_in(c, in, nm, p, p.region < 0, !scoped, &d, 0, LR_KEY_CONST);
  }
  if (o == ELAB_YES) { *cls = lr_class_of(c, d, NULL); return o; }
  if (o != ELAB_NO) return o;
  /* a builtin's, or a class made where the record does not see it */
  if (is_toplevel_const_name(nm)) {
    if (scoped) return ELAB_UNKNOWN;
    int ci = comp_builtin_class_named(c, nm);
    *cls = ci >= 0 ? ci : LR_UNKNOWN_CLASS;
    return ELAB_YES;
  }
  int ci = comp_class_at_ruby_path(c, nm);
  const LrClass *kc = ci >= 0 ? lr_class(r, ci) : NULL;
  if (ci < 0 && comp_class_c_name_exists(c, nm)) {
    for (int j = 0; j < c->nclasses; j++) {
      if (!c->classes[j].name || !sp_streq(c->classes[j].name, nm)) continue;
      const LrClass *jc = lr_class(r, j);
      if (!jc || !jc->nopen) { ci = j; kc = jc; break; }
    }
  }
  if ((ci >= 0 && (!kc || !kc->nopen)) || lr_reopened(r, nm) || !lr_const_seen(c, nm)) return ELAB_UNKNOWN;
  *miss = nm; *owner = in;
  return ELAB_NO;
}

int elab_const_ref_at(Compiler *c, int ref, int site, const char **miss, int *owner) {
  int cls;
  return c->lrec && lr_ready(c, elab_point_of(c, site)) ? lr_ref_at(c, ref, site, &cls, miss, owner) : ELAB_UNKNOWN;
}

/* The superclass the first header of cls naming one names, as the record
   resolved it there; -1 when it names none or one the record does not know */
int elab_class_super(Compiler *c, int cls) {
  const LrClass *k = c->lrec && c->lrec->recorded ? lr_class(c->lrec, cls) : NULL;
  return k && k->has_sup && k->sup >= 0 ? k->sup : -1;
}

int elab_body_visibility_at(Compiler *c, int node) {
  LoadRecord *r = c->lrec;
  if (!r || !lr_ready(c, elab_point_of(c, node))) return 0;
  elab_fresh(c);
  int e = node >= 0 && node < r->n ? r->at[node] : -1;
  if (e < 0 || (r->bits[node] & LR_LATE)) return 0;
  int f = r->st[e].frame, fnode = f >= 0 ? r->st[f].node : nt_root(c->nt, r->st[e].file);
  const LrDef *d = NULL;
  int o = lr_last_before(c, lr_hist(r, LR_KEY_VIS, fnode, "", 0), NULL, elab_point_of(c, node), 0, 0, &d);
  return o == ELAB_YES ? d->vis : o == ELAB_NO ? (f >= 0 ? BVIS_PUBLIC : BVIS_PRIVATE) : 0;
}

/* elab_method_vis_at's answer, also while the record is being made: the
   last version or visibility change of the name along the class's
   ancestors before p */
static int lr_vis_last(Compiler *c, int cls, const char *name, int sg, LoadPoint p, const LrDef **d) {
  *d = NULL;
  return lr_search(c, cls, sg, name, -1, p, p.region < 0, 1, d, 0) == ELAB_YES && *d ? (*d)->vis : -1;
}
static int lr_vis_at(Compiler *c, int cls, const char *name, int sg, LoadPoint p) {
  const LrDef *d;
  return lr_vis_last(c, cls, name, sg, p, &d);
}
/* (where p has no point, the answer is the load's end; a visibility word a method body runs, whose body may run
   before or after the call, leaves it unknown there: elab_method_body_word); -1 too where the last change before p is a word that only the run decides (elab_method_vis_gated: the visibility is the cell's) */
int elab_method_vis_at(Compiler *c, int cls, const char *name, int sg, LoadPoint p) {
  const LrDef *d = NULL;
  if (!lr_ready(c, p)) return -1;
  if (p.region < 0) {
    if (elab_method_body_word(c, name, sg)) return -1;
    if (c->lrec->recorded && elab_method_vis_varies(c, name)) {
      ElabVersion vs[32];
      int nv = elab_chain_versions(c, cls, sg, name, vs, 32);
      if (nv < 0) return -1;
      for (int i = 0; i < nv; i++)
        if (vs[i].v->kind != LR_UNDEF && vs[i].v->kind != LR_REMOVE && elab_version_vis(c, &vs[i]) < 0) return -1;
    }
  }
  int v = lr_vis_last(c, cls, name, sg, p, &d);
  return !sg && d && lr_word_gated(c, d) && elab_method_vis_gated(c, name) ? -1 : v;
}

/* See analyze.h. */
/* main's and Object's last entries of name before p (*md, *od), which
   share Object's method table, past their visibility words with skip_vis:
   which is the later, 1 main's, 2 Object's; 0 when neither has one; -1
   when the record cannot order them, or cannot tell which is live: an
   entry of either that may have run before p but not surely (a change
   under a condition, `if c; class Object; def m`) comes after the last
   sure one, read over both histories in the record's order as their one
   entry (lr_table_twin), or an entry of either may run again before p (a
   loop's body, lr_runs_again, as lr_own has it). */
static int elab_main_object_later(Compiler *c, const char *name, LoadPoint p, int skip_vis, const LrDef **md,
                                  const LrDef **od) {
  int oc = comp_core_class(c, CORE_OBJECT);
  const LrHist *oh = oc >= 0 ? lr_hist(c->lrec, oc, 0, name, 0) : NULL, *mh = lr_hist(c->lrec, LR_MAIN, 0, name, 0);
  *md = *od = NULL;
  int oo = oh ? lr_last_before(c, oh, NULL, p, 0, skip_vis, od) : ELAB_NO;
  int mo = lr_last_before(c, mh, NULL, p, 0, skip_vis, md);
  if (!lr_hist_unarmed(oh) && !lr_hist_unarmed(mh) &&
      (lr_last_before(c, mh, oh, p, 0, skip_vis, NULL) == ELAB_UNKNOWN ||
       lr_hist_runs_again(c, oh, p, skip_vis) || lr_hist_runs_again(c, mh, p, skip_vis))) {
    *md = *od = NULL;
    return -1;
  }
  if (oo != ELAB_YES || !*od) {
    *od = NULL;
    return mo == ELAB_YES && *md ? 1 : mo == ELAB_NO ? 0 : -1;
  }
  if (mo != ELAB_YES || !*md) return mo == ELAB_NO ? 2 : -1;
  int ord = elab_cmp(elab_point_of(c, (*md)->node), elab_point_of(c, (*od)->node));
  return ord == PROG_AFTER ? 1 : ord == PROG_BEFORE ? 2 : -1;
}
int elab_main_method_vis_at(Compiler *c, int node, const char *name) {
  LoadPoint p = elab_point_of(c, node);
  const LrDef *d = NULL;
  if (p.region < 0 || !name) return -1;
  int at = elab_method_at(c, LR_MAIN, name, 0, p, &d);
  if (at == ELAB_NO) return d ? -1 : 0;   /* (an undef or a removal: not read here) */
  if (at != ELAB_YES || !d || (d->kind != LR_DEF && d->kind != LR_DEFINE_METHOD && d->kind != LR_ALIAS) ||
      elab_own_method_at(c, LR_MAIN, name, p) != ELAB_YES)
    return -1;
  int v = elab_method_vis_at(c, LR_MAIN, name, 0, p);
  /* A visibility word in a reopened Object (`class Object; private :m;
     end`) changes main's method too, but the record files it in Object's
     own history: the later of the two last entries before p counts. */
  const LrDef *od = NULL, *md = NULL;
  int later = elab_main_object_later(c, name, p, 0, &md, &od);
  if (later < 0) return -1;
  if (od) {
    if (!md) return -1;
    /* An Object entry ahead of main's def (`alias_method :m, :to_s`)
       leaves main's def, alias (which holds the visibility of its source
       method, lr_original_vis) or visibility word the answer. An Object
       entry after main's last entry that is no visibility word is not
       read here. */
    if (later == 1 && md->kind != LR_DEF && md->kind != LR_ALIAS && md->kind != LR_VIS) return -1;
    if (later == 2 && od->kind != LR_VIS) return -1;
    if (later == 2) v = od->vis;
  }
  return core_bit_of_vis(v);
}

int elab_main_def_live_at(Compiler *c, int node, const char *name) {
  LoadPoint p = elab_point_of(c, node);
  const LrDef *md = NULL, *od = NULL;
  if (p.region < 0 || !name || !lr_ready(c, p)) return -1;
  /* (a visibility word changes no def) */
  int later = elab_main_object_later(c, name, p, 1, &md, &od);
  const LrDef *d = later == 1 ? md : later == 2 ? od : NULL;
  return d && (d->kind == LR_DEF || d->kind == LR_ALIAS) ? later == 1 : -1;
}

int elab_method_vis_held_from(Compiler *c, int cls, const char *name, int sg, LoadPoint p) {
  int vis = elab_method_vis_at(c, cls, name, sg, p);
  for (int k = cls, n = 0; vis >= 0 && k >= LR_MAIN && n < lr_chain_bound(c); k = lr_super(c, k), n++) {
    const LrHist *h = lr_hist(c->lrec, k, sg != 0, name, 0);
    for (int i = 0; h && i < h->n; i++) {
      const LrDef *v = &h->v[i];
      if (v->kind > LR_VIS || v->kind == LR_UNDEF || v->kind == LR_REMOVE) continue;
      /* an unplaced entry (a visibility call in a method body) runs at a
         point the record does not know */
      if (v->vis != vis && (v->unplaced || elab_cmp(elab_point_of(c, v->node), p) != PROG_BEFORE)) return -1;
    }
  }
  /* ... and a call of a program's method that may define something (its
     body may change the name's visibility, `def unhide = public(:foo)`)
     on the class at or after p. A send or an eval is passed over: in Ruby
     it can change a visibility too, but the forms that do are raised or
     refused today (`send(:public, :foo)` raises NoMethodError; class_eval,
     instance_eval and eval of a visibility word do not compile), and
     keeping the ones that name nothing of the kind (`x.send(:foo, 3)`)
     would turn the arm off for every program that sends. The record
     holds a send as opaque whatever it names (lr_opaque_call): reading a
     literal one as the call it names belongs there, not here */
  const LrHist *oh = vis >= 0 ? lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(cls), "", 0) : NULL;
  for (int i = 0; oh && i < oh->n; i++) {
    const char *nm = oh->v[i].kind == LR_OPAQUE ? nt_str(c->nt, oh->v[i].node, "name") : NULL;
    if (nm && !is_send_family(nm) && !is_eval_exec_family(nm) &&
        (oh->v[i].unplaced || elab_cmp(elab_point_of(c, oh->v[i].node), p) != PROG_BEFORE))
      return -1;
  }
  return vis;
}

/* ...are the arguments of word node all literal (asked once for the word, not for each of its entries) */
static int lr_word_lit(Compiler *c, int node) {
  long long lit = nt_int(c->nt, node, "word_literal", 0);
  if (!lit) nt_node_set_int((NodeTable *)c->nt, node, "word_literal", lit = lr_word_is_mf(c->nt, node) || lr_body_word(c->nt, node) ? 1 : 2);
  return lit == 1;
}
/* ...does a word's statement run whole where it is partial: no statement ahead of it in the frame may raise and skip it,
   no condition holds it, and the blocks around it surely run it? */
static int lr_word_stmt_runs(Compiler *c, int node, const LrStmt *s) {
  return s && s->region >= 0 && s->fpartial && !s->fmay && !s->may && !s->skip && !s->unsure && lr_word_reach_limits(c->nt, node) &&
         lr_word_lit(c, node);
}
/* ...does visibility version v (a word's at a point) apply though its statement is partial (in an iterator's block or
   a begin body with rescue clauses): a word whose versions the record makes only of the names it reaches
   (lr_word_reach_limits), where no statement ahead of it in the frame may raise and skip it (fmay), no condition
   holds it (may), and the blocks around it surely run it (LrStmt.skip, unsure)? It changes each of those names
   before the one it raises for, as CRuby's word does. Without a run-time cell for the word's visibility the record
   takes it either to have run or not: one surely not reached has not, as any partial statement's; one not known to
   be reached keeps every name's versions and copies (lr_word_reach), its statement as any partial statement. */
static int lr_word_runs(Compiler *c, const LrDef *v, const LrStmt *s) {
  return v->kind == LR_VIS && !v->body && !v->cut && lr_word_stmt_runs(c, v->node, s);
}
/* ...is def entry v an argument of a visibility word that runs (lr_word_stmt_runs)? The arguments run ahead of the word and
   whatever it raises for, so the def is made whenever the word's statement is reached, with the visibility the word gives it
   (`private(:m, def m; end)`, `private(def a; end, :missing)`): applied, as the word is. */
static int lr_def_arg_runs(Compiler *c, const LrDef *v) {
  if (v->kind != LR_DEF || v->body || v->node < 0) return 0;
  const int *par = lr_par(c, 1);
  int a = par ? par[v->node] : -1, w = a >= 0 && nt_kind(c->nt, a) == NK_ArrayNode ? par[a] : a;
  if (w >= 0 && nt_kind(c->nt, w) == NK_ArgumentsNode) w = par[w];
  LrStmt f;
  return w >= 0 && nt_kind(c->nt, w) == NK_CallNode && lr_word_stmt_runs(c, w, lr_form_stmt(c, w, &f));
}
/* Does the registration apply entry v as the load phase ends
   (lr_stmt_applied, at v's point now) */
static int lr_applied(Compiler *c, const LrDef *v) {
  LoadRecord *r = elab_fresh(c);
  if (v->absent || v->unplaced == LR_UNPLACED_LATER) return 0;
  LrStmt f;
  const LrStmt *s = lr_form_facts(c, v->node, lr_stmt_of(r, v->node), &f);
  if (v->kind == LR_DEF && s && lr_def_arg_runs(c, v)) {   /* (a def a running word takes: its statement's partial run aside) */
    LrStmt whole = *s;
    whole.fpartial = 0;
    return lr_def_applied(c, v->node, &whole, v->unplaced, v->may);
  }
  if (v->kind == LR_DEF || v->kind == LR_DEFINE_METHOD) return lr_def_applied(c, v->node, s, v->unplaced, v->may);
  if (lr_word_runs(c, v, s)) {   /* (the names it reaches, its statement's partial run aside: lr_word_reach) */
    LrStmt whole = *s;
    whole.fpartial = 0;
    return lr_stmt_applied(&whole, v->unplaced, v->may);
  }
  return lr_stmt_applied(s, v->unplaced, v->may);
}

/* A history's end-of-load entries (ElabSurface); 0 when it has none. The
   entries bodies make (LrDef.body), which the registration does not apply,
   give no entry but the visibility, where no applied entry gives one: the
   last one's, as the bodies leave it once they ran (a method they define
   has it wherever it is defined, as a word under a condition of a class
   body is taken as run) */
static int lr_surface_of(Compiler *c, const LrHist *h, ElabSurface *s) {
  *s = (ElabSurface){ h->name, NULL, -1, -1, -1, 0, 0, 0, 0 };
  int body = -1, bvis = -1;
  for (int j = 0; j < h->n; j++) {
    const LrDef *v = &h->v[j];
    if (v->body && v->kind <= LR_VIS && v->kind != LR_UNDEF && v->kind != LR_REMOVE) bvis = v->vis, body = body < 0 ? v->node : body;
    int ap = v->kind > LR_VIS ? 0 : lr_applied(c, v);
    if (!ap) continue;
    s->node = v->node;
    if (v->kind != LR_UNDEF && v->kind != LR_REMOVE) {
      s->vis = (signed char)v->vis;
      if (s->first < 0) s->first = v->node;
    }
    if (ap == 2) continue;
    s->reader |= v->kind == LR_READER; s->writer |= v->kind == LR_WRITER;
    s->undef |= v->kind == LR_UNDEF; s->copy |= v->kind == LR_COPY;
    if (v->kind == LR_ALIAS) s->alias = v->target;
  }
  if (s->vis < 0 && body >= 0) {
    s->vis = (signed char)bvis, s->first = body;
    if (s->node < 0) s->node = body;
  }
  return s->node >= 0;
}

/* The open bit of every method history, once for all of them, as of the
   entries recorded (a later entry, or the record made again, asks for it
   anew): some version of the history after its last applied-1 version is
   applied 2 (under a run-time condition in its class body) or partial (in
   an iterator's block or a begin body with rescue clauses, at a point),
   which the registration leaves to the run time. A visibility change is no
   version. */
static void lr_open_make(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (r->opened == r->nentries) return;
  for (int i = 0; i < r->nhist; i++) {
    LrHist *h = &r->hist[i];
    h->open = 0;
    if (h->a < LR_MAIN) continue;
    for (int j = h->n - 1; j >= 0 && !h->open; j--) {
      const LrDef *v = &h->v[j];
      if (v->kind > LR_REMOVE) continue;
      int ap = lr_applied(c, v);
      if (ap == 1) break;
      LrStmt f;
      const LrStmt *s = lr_form_stmt(c, v->node, &f);
      h->open = ap == 2 || (s && s->region >= 0 && s->fpartial);
    }
  }
  r->opened = r->nentries;
}

int elab_history_open(Compiler *c, int cls, int sg, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return 0;
  const LrHist *h = lr_hist(r, cls, sg != 0, name, 0);
  if (!h) return 0;
  lr_open_make(c);
  return h->open;
}

int elab_history_absent(Compiler *c, int cls, int sg, const char *name) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded ? lr_hist(r, cls, sg != 0, name, 0) : NULL;
  if (!h) return 0;
  lr_open_make(c);
  for (int j = 0; h->open && j < h->n; j++)
    if (lr_is_version(&h->v[j]) && lr_applied(c, &h->v[j]) == 1) return 0;
  return h->open;
}

void elab_open_histories(Compiler *c, void (*fn)(void *arg, int cls, int sg, const char *name), void *arg) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  lr_open_make(c);
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->open) fn(arg, h->a, h->b, h->name);
  }
}

const ElabSurface *elab_class_surface(Compiler *c, int cls, int sg, int *n) {
  LoadRecord *r = c->lrec;
  *n = 0;
  if (!r || !r->recorded || !lr_class(r, cls)) return NULL;
  if (!r->surf_at) {   /* every class side's at once: a count, then a fill */
    int nk = 2 * r->ncls + 1;
    ElabSurface t;
    r->surf_at = sp_xcalloc((size_t)nk, sizeof *r->surf_at);
    for (int i = 0; i < r->nhist; i++)
      if (r->hist[i].a >= LR_MAIN && lr_class(r, r->hist[i].a) && lr_surface_of(c, &r->hist[i], &t))
        r->surf_at[2 * (r->hist[i].a + 1) + r->hist[i].b + 1]++;
    for (int k = 1; k < nk; k++) r->surf_at[k] += r->surf_at[k - 1];
    r->surf = sp_xmalloc(sizeof *r->surf * (size_t)(r->surf_at[nk - 1] + 1));
    int *fill = sp_xmalloc(sizeof *fill * (size_t)nk);
    memcpy(fill, r->surf_at, sizeof *fill * (size_t)nk);
    for (int i = 0; i < r->nhist; i++)
      if (r->hist[i].a >= LR_MAIN && lr_class(r, r->hist[i].a) && lr_surface_of(c, &r->hist[i], &t))
        r->surf[fill[2 * (r->hist[i].a + 1) + r->hist[i].b]++] = t;
    free(fill);
  }
  int k = 2 * (cls + 1) + (sg != 0);
  *n = r->surf_at[k + 1] - r->surf_at[k];
  return r->surf + r->surf_at[k];
}

/* elab_entries' order: class side, statement, argument, reader first */
typedef struct { ElabEntry e; long long at; int arg; } LrEntryKey;
static int lr_entry_cmp(const void *x, const void *y) {
  const LrEntryKey *a = x, *b = y;
  if (a->e.cls != b->e.cls) return a->e.cls < b->e.cls ? -1 : 1;
  if (a->e.sg != b->e.sg) return a->e.sg < b->e.sg ? -1 : 1;
  if (a->at != b->at) return a->at < b->at ? -1 : 1;
  if (a->arg != b->arg) return a->arg < b->arg ? -1 : 1;
  return a->e.kind - b->e.kind;
}

/* The place among the names form `node` lists (a call's arguments, an
   undef's names) of the one that gives `name` (an attr writer's by its
   base name); 0 for a form of one name */
static int lr_entry_arg(const NodeTable *nt, int node, const char *name, int writer) {
  int an = nt_kind(nt, node) == NK_CallNode ? nt_ref(nt, node, "arguments") : -1, ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : nt_kind(nt, node) == NK_UndefNode ? nt_arr(nt, node, "names", &ac) : NULL;
  size_t bl = strlen(name) - (size_t)(writer != 0);
  for (int i = 0; i < ac; i++) {
    const char *a = vis_arg_name(nt, av[i]);
    if (a && strlen(a) == bl && !strncmp(a, name, bl)) return i;
  }
  return 0;
}

/* See analyze.h. */
unsigned long elab_hist_gen(Compiler *c) {
  return c->lrec && c->lrec->recorded ? c->lrec->hgen + 1 : 0;
}
ElabEntry *elab_entries(Compiler *c, unsigned mask, int *n) {
  LoadRecord *r = c->lrec;
  int k = 0, cap = 0;
  LrEntryKey *v = NULL;
  for (int i = 0; r && r->recorded && i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < LR_MAIN || !lr_class(r, h->a)) continue;
    for (int j = 0; j < h->n; j++) {
      const LrDef *d = &h->v[j];
      if (!(mask >> d->kind & 1)) continue;
      /* (a body's module_function copy: the method it makes, whose version cell tells whether it is there yet; none
         where the body never runs) */
      int ap = d->body && d->kind == LR_COPY ? (lr_run_points(c), lr_def_from(c->lrec, d->body) != LR_NEVER) : lr_applied(c, d);
      if (ap != 1 && !(ap == 2 && (mask & ELAB_ENTRY_MAY))) continue;
      v = lr_grow(v, &cap, k, sizeof *v);
      v[k++] = (LrEntryKey){ { h->a, h->b, d->kind, d->node, h->name, d->target, d->scope, d->body != 0 }, elab_sort_key(c, d->node),
                             lr_entry_arg(c->nt, d->node, h->name, d->kind == LR_WRITER) };
    }
  }
  qsort(v, (size_t)k, sizeof *v, lr_entry_cmp);
  ElabEntry *out = sp_xmalloc(sizeof *out * (size_t)(k ? k : 1));
  for (int i = 0; i < k; i++) out[i] = v[i].e;
  free(v);
  *n = k;
  return out;
}

/* An alias or alias_method whose original the class has no method of where
   it runs raises NameError there, and makes no method (`undefined method 'm'
   for class 'K'`, 'module' for a module's, `class '#<Class:K>'` for a
   singleton's): the record answers none at the alias's point as it does for
   a call (elab_call_method: a def after it, a name nothing defines; not an
   undef, a name that code the record cannot follow or a version it does not
   place may supply), and no builtin on the chain answers the name
   (cplan_other_answers, which reads the registered accessors: asked after
   them). Such a version is dropped from the
   histories (LrDef.absent) and the statement carries its message, which
   codegen raises where the statement runs. An alias made in a method body
   runs when the body does, and one in a class that has no name, or in one the
   record cannot follow, is not asked. */
void elab_absent_aliases(Compiler *c) {
  LoadRecord *r = c->lrec;
  NodeTable *nt = (NodeTable *)c->nt;
  int dropped = 0;
  for (int i = 0; r && r->recorded && i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < LR_MAIN || h->a >= c->nclasses || !lr_class(r, h->a)) continue;
    for (int j = 0; j < h->n; j++) {
      LrDef *v = &h->v[j];
      if (v->kind != LR_ALIAS || !v->target || v->unplaced || v->body || v->absent) continue;
      if (elab_call_method(c, v->node, h->a, v->target, h->b, 0) != ELAB_NO || cplan_other_answers(c, h->a, h->b, v->target, 0)) continue;
      /* (a `class Class` reopening is registered as the module Class__reopen) */
      int reopen = h->a != LR_MAIN && h->a == comp_core_class(c, CORE_CLASS_REOPEN);
      const char *cn = h->a == LR_MAIN ? "Object" : reopen ? "Class" : comp_class_anonymous(c, h->a) ? NULL : class_ruby_name(c, h->a);
      if (!cn) continue;
      char msg[512];
      int mod = h->a != LR_MAIN && !reopen && comp_class_is_module(c, &c->classes[h->a]);
      if (h->b) snprintf(msg, sizeof msg, "undefined method '%s' for class '#<Class:%s>'", v->target, cn);
      else snprintf(msg, sizeof msg, "undefined method '%s' for %s '%s'", v->target, mod ? "module" : "class", cn);
      nt_node_set_str(nt, v->node, "alias_absent", msg);
      v->absent = 1;
      dropped = 1;
    }
  }
  if (!dropped) return;
  lr_entries_changed(r);
}

/* The kind of a class side's last version, -1 for none, and whether any
   version is an accessor (*attr). `c` set: only the versions the load
   applies at their point (lr_applied 1), and no undef or removal. */
static int lr_attr_last_kind(Compiler *c, const LrHist *h, int *attr) {
  int last = -1;
  *attr = 0;
  for (int j = 0; h && j < h->n; j++) {
    const LrDef *v = &h->v[j];
    if (!lr_is_version(v)) continue;
    if (c && (v->kind == LR_UNDEF || v->kind == LR_REMOVE || lr_applied(c, v) != 1)) continue;
    *attr |= v->kind == LR_READER || v->kind == LR_WRITER;
    last = v->kind;
  }
  return last;
}

/* Does a history (either side) mix accessor versions and method versions (a def's or a define_method's), in
   either order? */
static int lr_attr_mixed(const LrHist *h) {
  int attr = 0, def = 0;
  lr_attr_last_kind(NULL, h, &attr);
  for (int j = 0; h && j < h->n; j++)
    def |= lr_is_version(&h->v[j]) && (h->v[j].kind == LR_DEF || h->v[j].kind == LR_DEFINE_METHOD);
  return attr && def;
}

/* Is accessor version d one of a statement of a body in a value the record placed (lr_nested_body) that may not run
   where its statement does (LR_MAY_IN)? With no def in its history it is a method of its own, taken as run with the
   body, as a top-level body's under `if` is: the plan has no cell that says whether a lone accessor ran. */
static int lr_attr_placed_may(Compiler *c, const LrDef *d) {
  const LrStmt *s = d->may == LR_MAY_IN ? lr_stmt_of(c->lrec, d->node) : NULL;
  int i = -1;
  const struct LrNbody *b = s ? lr_nbody_stmt(c, d->node, s->node, &i) : NULL;
  return b && i < b->placed;
}

/* (an accessor's version under a run-time condition of a class body, lr_applied 2) */
static int lr_cond_accessor(Compiler *c, const LrDef *d) {
  return (d->kind == LR_READER || d->kind == LR_WRITER) && !d->body && lr_applied(c, d) == 2;
}
/* (does history h hold one?) */
static int lr_hist_cond_accessor(Compiler *c, const LrHist *h) {
  for (int j = 0; j < h->n; j++)
    if (lr_is_version(&h->v[j]) && lr_cond_accessor(c, &h->v[j])) return 1;
  return 0;
}
/* See analyze.h. */
int elab_method_cond_accessor(Compiler *c, const char *name) {
  LoadRecord *r = c->lrec;
  const LrVers *x = r && r->recorded && name ? lr_vers(r, name) : NULL;
  for (int i = x ? x->first : -1; i >= 0; i = r->hist[i].nlink)
    if (lr_hist_cond_accessor(c, &r->hist[i])) return 1;
  return 0;
}
/* See analyze.h. */
int elab_hist_cond_accessor(Compiler *c, int hist) {
  LoadRecord *r = c->lrec;
  return r && r->recorded && hist >= 0 && hist < r->nhist && lr_hist_cond_accessor(c, &r->hist[hist]);
}

/* Is accessor version d one of a statement that runs only in part (LrStmt.fpartial: a body with rescue clauses, a
   class body's own among them), which the registration does not apply? It is a method of its own, as a def there
   is, defined where its statement runs. */
static int lr_attr_partial(Compiler *c, const LrDef *d) {
  LrStmt f;
  const LrStmt *s = d->absent || d->unplaced ? NULL : lr_form_facts(c, d->node, lr_stmt_of(c->lrec, d->node), &f);
  return s && s->region >= 0 && s->fpartial;
}

/* See analyze.h. */
ElabEntry *elab_replaced_attrs(Compiler *c, int *n) {
  LoadRecord *r = c->lrec;
  ElabEntry *out = NULL;
  int k = 0, cap = 0;
  for (int i = 0; r && r->recorded && i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < 0) continue;
    int mixed = lr_attr_mixed(h);
    /* (or, on a class side, one whose visibility a method body's word sets: lr_body_word_of) */
    int word = h->b && lr_body_word_of(h);
    /* (or one that holds an accessor under a run-time condition of a class body, whose entry tells by the cells
       whether it ran: every accessor version of it a method of its own, elab_hist_cond_accessor) */
    int cond = lr_hist_cond_accessor(c, h);
    for (int j = 0; j < h->n; j++) {
      const LrDef *d = &h->v[j];
      if ((d->kind != LR_READER && d->kind != LR_WRITER) || !lr_is_version(d) ||
          !(mixed || word || cond || d->body || lr_attr_placed_may(c, d) || lr_attr_partial(c, d))) continue;
      out = lr_grow(out, &cap, k, sizeof *out);
      out[k++] = (ElabEntry){ h->a, h->b, d->kind, d->node, h->name, NULL, d->scope };
    }
  }
  *n = k;
  return out;
}

/* See analyze.h. */
int elab_attr_mixed(Compiler *c, const ElabEntry *e) {
  return c->lrec && lr_attr_mixed(lr_hist(c->lrec, e->cls, e->sg, e->name, 0));
}

/* See analyze.h. */
void elab_attr_scope(Compiler *c, const ElabEntry *e, int scope) {
  LrHist *h = c->lrec ? lr_hist(c->lrec, e->cls, e->sg, e->name, 0) : NULL;
  for (int j = 0; h && j < h->n; j++)
    if (h->v[j].node == e->node && h->v[j].kind == e->kind) h->v[j].scope = scope;
}

/* See analyze.h. */
int elab_attr_lone(Compiler *c, const ElabEntry *e) {
  const LrHist *h = c->lrec ? lr_hist(c->lrec, e->cls, e->sg, e->name, 0) : NULL;
  return h && !lr_attr_mixed(h) && h->b && lr_body_word_of(h);
}

/* See analyze.h. */
int elab_attr_replaced(Compiler *c, int cls, int sg, const char *name) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded && cls >= 0 ? lr_hist(r, cls, sg, name, 0) : NULL;
  for (int j = 0; h && j < h->n; j++)
    if ((h->v[j].kind == LR_READER || h->v[j].kind == LR_WRITER) && h->v[j].scope) return 1;
  return 0;
}

/* See analyze.h. */
int elab_inst_attr_replaced(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c->lrec;
  const LrHist *h = r && r->recorded && cls >= 0 ? lr_hist(r, cls, 0, name, 0) : NULL;
  int attr = 0, last = lr_attr_last_kind(c, h, &attr);
  return attr && last != LR_READER && last != LR_WRITER;
}

/* The node of the last attr_* entry for name on cls's instance side, or of
   a module's it prepends or includes, the way a lookup meets them; -1 */
static int lr_accessor_in(Compiler *c, int cls, const char *name, int depth) {
  const ClassInfo *k = &c->classes[cls];
  const LrHist *h = lr_hist(c->lrec, cls, 0, name, 0);
  int node = -1;
  for (int m = k->nprepended_mods - 1; node < 0 && depth < 16 && m >= 0; m--)
    node = lr_accessor_in(c, k->prepended_mods[m], name, depth + 1);
  for (int j = h ? h->n - 1 : -1; node < 0 && j >= 0; j--)
    if ((h->v[j].kind == LR_READER || h->v[j].kind == LR_WRITER) && lr_applied(c, &h->v[j]) == 1) node = h->v[j].node;
  for (int m = k->nincluded_mods - 1; node < 0 && depth < 16 && m >= 0; m--)
    node = lr_accessor_in(c, k->included_mods[m], name, depth + 1);
  return node;
}
/* See analyze.h. */
int elab_accessor_node(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c->lrec;
  int node = -1;
  for (int k = cls; node < 0 && r && r->recorded && k >= 0 && k < c->nclasses; k = c->classes[k].parent)
    node = lr_accessor_in(c, k, name, 0);
  return node;
}

/* (every entry, one that only writes too: the macro splice in analyze_ct.c
   runs code at compile time that may read the instance variable it wrote) */
int elab_opaque_before(Compiler *c, int cls, LoadPoint p) {
  if (!lr_ready(c, p)) return ELAB_UNKNOWN;
  return lr_last_before(c, lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(cls), "", 0), NULL, p, p.region < 0, 0, NULL);
}

/* ...leaving out a class-body macro call the walk ran and left as written,
   whose run wrote the class's instance variables alone (ct_state_note marks
   it ct_state_only): the record keeps it as code it does not follow, and
   the macro form follows that state itself */
int elab_opaque_before_bar_state(Compiler *c, int cls, LoadPoint p, int *writes) {
  int o = elab_opaque_before(c, cls, p);
  const LrHist *h = o != ELAB_NO ? lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(cls), "", 0) : NULL;
  if (writes) *writes = 0;
  for (int i = 0; h && i < h->n; i++) {
    if (h->v[i].node >= 0 && nt_int(c->nt, h->v[i].node, "ct_state_only", 0)) continue;
    /* ...and, asked with `writes`, code that writes instance variables or
       class variables and no more (LR_OPAQUE_WRITES): the run then takes
       none of self's instance variables for known (*writes), so what it
       wrote is never read stale */
    if (writes && h->v[i].vis == LR_OPAQUE_WRITES) { *writes = 1; continue; }
    return o;
  }
  return h ? ELAB_NO : o;
}

/* The bodies and mixins of a class, once the record is made */
const LrOpen *elab_class_bodies(Compiler *c, int cls, int *n) {
  LrClass *k = c->lrec && c->lrec->recorded ? lr_class(c->lrec, cls) : NULL;
  *n = k ? k->nopen : 0;
  /* each body as the tree has it now: a pass after the walk may give an
     empty class its statements */
  for (int i = 0; i < *n; i++) k->open[i].body = class_def_body(c->nt, k->open[i].node);
  return k ? k->open : NULL;
}

static int lr_body_cmp(const void *a, const void *b) {
  const int *x = a, *y = b;
  return x[0] < y[0] ? -1 : x[0] > y[0];
}

ElabBody *elab_all_bodies(Compiler *c, int *n) {
  LoadRecord *r = elab_fresh(c);
  int tot = 0, k = 0, nr = 0;
  for (int ci = 0; ci < c->nclasses; ci++) { int no = 0; elab_class_bodies(c, ci, &no); tot += no + 1; }
  ElabBody *v = malloc(sizeof *v * (size_t)(tot > 0 ? tot : 1));
  int (*rest)[3] = sp_xmalloc(sizeof *rest * (size_t)(tot > 0 ? tot : 1));   /* (seq, class, body) */
  if (!v || !rest) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int ci = 0; ci < c->nclasses; ci++) {
    int no = 0, d = -1, from0 = nr;
    const LrOpen *o = elab_class_bodies(c, ci, &no);
    int dn = c->classes[ci].def_node, own = 0;
    for (int i = 0; i < no; i++) if (o[i].node == dn) { d = i; own = 1; }
    /* every class has its definition's body, an empty one too, also where
       the record holds no opening of it (a class a pass makes) */
    if (!own) v[k++] = (ElabBody){ ci, class_def_body(c->nt, dn) };
    for (int i = 0; i < no; i++) {
      if (i <= d) v[k++] = (ElabBody){ ci, o[i].body };
      else { rest[nr][0] = r->at[o[i].node]; rest[nr][1] = ci; rest[nr][2] = o[i].body; nr++; }
    }
    /* the frames whose `K.include M` the record takes as K's (a statement
       marked mixin_by_record), each once, where the statement runs */
    int nmx = 0;   /* (ci's own later bodies and frames are rest[from0..]) */
    const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (!nt_int(c->nt, mx[i].node, "mixin_by_record", 0) || (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND)) continue;
      int fb = lr_frame_body(c->nt, mx[i].open), seen = 0;
      for (int q = from0; q < nr && !seen; q++) seen = rest[q][1] == ci && rest[q][2] == fb;
      if (fb < 0 || seen) continue;
      if (nr >= tot) {
        tot = tot * 2 + 4;
        v = sp_xrealloc(v, sizeof *v * (size_t)tot);
        rest = sp_xrealloc(rest, sizeof *rest * (size_t)tot);
      }
      rest[nr][0] = r->at[mx[i].node]; rest[nr][1] = ci; rest[nr][2] = fb; nr++;
    }
  }
  qsort(rest, (size_t)nr, sizeof *rest, lr_body_cmp);
  for (int i = 0; i < nr; i++) v[k++] = (ElabBody){ rest[i][1], rest[i][2] };
  free(rest);
  *n = k;
  return v;
}

/* The frame of class cls's record-taken mixins (mixin_by_record) whose
   statements are in list body, or -1 */
int elab_foreign_mixin_open(Compiler *c, int cls, int body) {
  int nmx = 0;
  const LrMixin *mx = elab_class_mixins(c, cls, &nmx);
  for (int i = 0; i < nmx; i++)
    if (nt_int(c->nt, mx[i].node, "mixin_by_record", 0) && lr_frame_body(c->nt, mx[i].open) == body) return mx[i].open;
  return -1;
}

/* The statement lists of the frames whose mixins of cls the record takes
   (mixin_by_record) that are a singleton's (a `class << self` body), each
   once, in the order they run; *n of them; the caller frees */
int *elab_foreign_mixin_bodies(Compiler *c, int cls, int *n) {
  int nmx = 0, k = 0;
  const LrMixin *mx = elab_class_mixins(c, cls, &nmx);
  int *v = sp_xmalloc(sizeof(int) * (size_t)(nmx ? nmx : 1));
  for (int i = 0; i < nmx; i++) {
    if (!nt_int(c->nt, mx[i].node, "mixin_by_record", 0) || (mx[i].kind != LR_EXTEND && mx[i].kind != LR_SG_PREPEND)) continue;
    int fb = lr_frame_body(c->nt, mx[i].open), seen = 0;
    for (int q = 0; q < k && !seen; q++) seen = v[q] == fb;
    if (fb >= 0 && !seen) v[k++] = fb;
  }
  *n = k;
  return v;
}

const LrMixin *elab_class_mixins(Compiler *c, int cls, int *n) {
  const LrClass *k = c->lrec && c->lrec->recorded ? lr_class(c->lrec, cls) : NULL;
  *n = k ? k->nmix : 0;
  return k ? k->mix : NULL;
}

/* The list that executes a conditional include or prepend inside its
   class body. A repeat or rescue can skip the statement, so the guard is
   written in that list each time the mixin itself runs. */
int elab_conditional_mixin_list(Compiler *c, const LrMixin *m) {
  const LrStmt *s = lr_stmt_of(elab_fresh(c), m->node);
  int frame;
  if (!s || s->region < 0 || s->kept || !(s->fmay || s->bmay || s->fpartial)) return -1;
  if (s->fpartial && (s->rep < 0 || elab_in_unplaced_block(c, m->node))) return -1;
  int list = elab_stmt_list(c, m->node, &frame);
  return list >= 0 && frame == m->open ? list : -1;
}

/* See analyze.h. A builtin module's name is asked before the alias chain,
   which reads every constant write: a class's includes of Comparable or
   Enumerable are asked for on every ancestor walk. */
int elab_module_named(Compiler *c, const char *nm) {
  int id = nm ? comp_builtin_class_named(c, nm) : -1;
  if (id >= 0 || !nm) return id;
  if (builtin_mixin_module_id(nm)) return builtin_mixin_module_id(nm);
  const char *al = resolve_class_alias_chain(c, nm);
  if (!al) return -1;
  id = comp_builtin_class_named(c, al);
  return id >= 0 ? id : builtin_mixin_module_id(al) ? builtin_mixin_module_id(al) : -1;
}

int elab_defines(Compiler *c, int cls, const char *name) {
  const LrHist *h = c->lrec && c->lrec->recorded ? lr_hist(c->lrec, cls, 0, name, 0) : NULL;
  for (int i = 0; h && i < h->n; i++)
    if (h->v[i].kind == LR_DEF) return 1;
  return 0;
}

int elab_mixin_module(Compiler *c, const LrMixin *m) {
  if (m->mod >= 0) return m->mod;
  NodeKind k = m->ref >= 0 ? nt_kind(c->nt, m->ref) : NK_NilNode;
  if (!nt_is_const_ref_kind(k)) return -1;
  int mod = const_node_class_index(c, m->ref);
  if (mod < 0) mod = elab_module_named(c, key_name(c, m->ref));
  return const_path_builtin_other(c, m->ref, mod) ? -1 : mod;
}

/* ---- SPINEL_ELAB_CHECK ---- */
int elab_check_on(Compiler *c) { return lr_get(c)->check; }

static LrCheck *lr_family(LoadRecord *r, const char *reader) {
  for (int i = 0; i < LR_CHECK_MAX; i++) {
    if (!r->fam[i].reader) r->fam[i].reader = reader;
    if (r->fam[i].reader == reader || sp_streq(r->fam[i].reader, reader)) return &r->fam[i];
  }
  return &r->fam[LR_CHECK_MAX - 1];
}

static const char *lr_order_name(int o) {
  return o == PROG_BEFORE ? "before" : o == PROG_AFTER ? "after" : o == PROG_SAME ? "same" : "unknown";
}

static void lr_node_desc(Compiler *c, int id, char *buf, size_t sz) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = elab_fresh(c);
  if (id < 0 || id >= r->n) { snprintf(buf, sz, "%d", id); return; }
  snprintf(buf, sz, "%d(%s line %d file %d at #%d)", id, nt_type(nt, id), (int)nt_int(nt, id, "node_line", 0),
           (int)nt_int(nt, id, "node_file", 0), r->at[id]);
}

/* prog_order answered `now` for (a, b), asked by `reader` */
void elab_check_order(Compiler *c, const char *reader, int a, int b, int now) {
  LoadRecord *r = lr_get(c);
  int rec = elab_order(c, a, b);
  LrCheck *f = lr_family(r, reader);
  f->asked++;
  if (rec == now) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char da[96], db[96];
  lr_node_desc(c, a, da, sizeof da); lr_node_desc(c, b, db, sizeof db);
  fprintf(stderr, "spinel-elab-check: order reader=\"%s\" a=%s b=%s now=%s record=%s\n",
          reader, da, db, lr_order_name(now), lr_order_name(rec));
}

/* prog_sort put the nodes of v in the order `now`; the record's is `rec` */
void elab_check_sort(Compiler *c, const int *now, const int *rec, int n, const int *node_of) {
  LoadRecord *r = lr_get(c);
  LrCheck *f = lr_family(r, "prog_sort");
  int moved = 0, first = -1;
  for (int i = 0; i < n; i++) if (now[i] != rec[i]) { moved++; if (first < 0) first = i; }
  f->asked++;
  if (!moved) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char da[96], db[96];
  lr_node_desc(c, node_of ? node_of[now[first]] : now[first], da, sizeof da);
  lr_node_desc(c, node_of ? node_of[rec[first]] : rec[first], db, sizeof db);
  fprintf(stderr, "spinel-elab-check: sort n=%d moved=%d at=%d now=%s record=%s\n", n, moved, first, da, db);
}

/* The map the walk made as it went (was, wbits: each node's point at its
   first visit, -2 for one it did not reach) against the climb's */
static void lr_check_map(Compiler *c, const int *was, const unsigned char *wbits) {
  LoadRecord *r = c->lrec;
  LrCheck *f = lr_family(r, "the walk's map");
  for (int id = 0; id < r->n; id++) {
    if (was[id] == -2) continue;
    f->asked++;
    if (was[id] == r->at[id] && wbits[id] == r->bits[id]) continue;
    f->differ++;
    if (r->shown++ >= LR_CHECK_SHOW) continue;
    char d[96];
    lr_node_desc(c, id, d, sizeof d);
    fprintf(stderr, "spinel-elab-check: map node=%s walk=#%d bits=%d\n", d, was[id], wbits[id]);
  }
}

/* The version call_target decided for call id in the call plan's frame
   (vi, found from class dc) against the one the map as it is answers (now,
   from ndc), asked while the pass that appends nodes then runs. A
   lowering that moves a call so that its version changes shows here. */
void elab_check_version(Compiler *c, int id, int vi, int dc, int now, int ndc) {
  LoadRecord *r = lr_get(c);
  LrCheck *f = lr_family(r, "the call plan's versions");
  f->asked++;
  if (vi == now && dc == ndc) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char d[96];
  lr_node_desc(c, id, d, sizeof d);
  fprintf(stderr, "spinel-elab-check: plan pass=%s node=%s version=%d/%d class=%d/%d (plan/now)\n",
          c->nt->pass ? c->nt->pass : "-", d, vi, now, dc, ndc);
}

/* The class elab_class_ref_at answered in its frame for reference node
   (ci) against the one the map as it is answers */
static void lr_check_class_ref(Compiler *c, int node, int ci) {
  LoadRecord *r = c->lrec;
  LrCheck *f = lr_family(r, "class references in the frame");
  int now = lr_class_ref_at(c, node, NULL);
  f->asked++;
  if (ci == now) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char d[96];
  lr_node_desc(c, node, d, sizeof d);
  fprintf(stderr, "spinel-elab-check: class-ref pass=%s node=%s class=%d/%d (frame/now)\n",
          c->nt->pass ? c->nt->pass : "-", d, ci, now);
}

/* The record as --dump-load-record prints it */
static char *lr_dump_text(Compiler *c) {
  FILE *f = tmpfile();
  if (!f) return NULL;
  elab_dump(c, f);
  long n = ftell(f);
  char *t = sp_xmalloc((size_t)n + 1);
  rewind(f);
  t[fread(t, 1, (size_t)n, f)] = 0;
  fclose(f);
  return t;
}

/* The record the walk made as it went (walked, as dumped) against the one
   made again after it */
static void lr_check_walked(Compiler *c, const char *walked) {
  LoadRecord *r = c->lrec;
  char *again = lr_dump_text(c);
  LrCheck *f = lr_family(r, "the walk's record");
  f->asked++;
  if (again && !sp_streq(walked, again)) {
    f->differ++;
    const char *a = walked, *b = again;
    while (*a && *a == *b) a++, b++;
    while (a > walked && a[-1] != '\n') a--, b--;
    if (r->shown++ < LR_CHECK_SHOW)
      fprintf(stderr, "spinel-elab-check: record walk=\"%.*s\" after=\"%.*s\"\n", (int)strcspn(a, "\n"), a, (int)strcspn(b, "\n"), b);
  }
  free(again);
}

/* ---- --dump-load-record ---- */
void elab_dump(Compiler *c, FILE *out) {
  LoadRecord *r = elab_fresh(c);
  const NodeTable *nt = c->nt;
  fprintf(out, "load record: %d points, %d regions\n", r->nst, r->nregion);
  if (g_require_unread) fputs("unread files: possible\n", out);
  for (int e = 0; e < r->nst; e++) {
    const LrStmt *s = &r->st[e];
    int cp = nt_ref(nt, s->node, "constant_path");
    NodeKind sk = nt_kind(nt, s->node);
    const char *nm = cp >= 0 ? key_name(c, cp)
                     : sk == NK_LocalVariableReadNode || comp_is_local_write(sk) ? nt_wname(nt, s->node)   /* (the name written, not the slot) */
                     : key_name(c, s->node);
    fprintf(out, "%*sr%d #%d%s f%d %s%s%s line %d\n", 2 * s->depth, "", s->region, e, s->may ? " may" : "",
            s->file, nt_type(nt, s->node), nm ? " " : "", nm ? nm : "", (int)nt_int(nt, s->node, "node_line", 0));
  }
  /* when each placed block runs, as the syntax tells (elab_block_runs),
     where it tells more than "not known" */
  for (int id = 0; id < r->n; id++) {
    int pe = nt_kind(nt, id) == NK_PostExecutionNode, b = pe ? -1 : nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "block") : -1;
    int runs = r->at[id] < 0 || (!pe && (b < 0 || nt_kind(nt, b) != NK_BlockNode)) ? ELAB_BLK_UNKNOWN : elab_block_runs(c, id);
    if (runs != ELAB_BLK_UNKNOWN)
      fprintf(out, "block %s line %d: %s\n", pe ? "END" : nt_str(nt, id, "name"), (int)nt_int(nt, id, "node_line", 0),
              runs == ELAB_BLK_LATER ? "later" : runs == ELAB_BLK_NOW ? "now" : "assumed");
  }
  if (!r->recorded) return;
  lr_open_make(c);
  static const char *const kinds[] = { "def", "define_method", "reader", "writer", "alias", "copy", "undef", "remove", "vis", "write", "opaque" };
  static const char *const words[] = { "", "module_function", "public", "private", "protected" };
  static const char *const mixes[] = { "include", "extend", "prepend", "singleton_prepend" };
  static const char *const vars[] = { "$", "main ", "const " };
  for (int ci = LR_MAIN; ci + 1 < r->ncls; ci++) {
    const LrClass *k = lr_class(r, ci);
    if (!k || (!k->nopen && !k->nmix)) continue;
    fprintf(out, "class %s:", ci == LR_MAIN ? "main" : c->classes[ci].name);
    for (int i = 0; i < k->nopen; i++) fprintf(out, " body#%d", elab_point_of(c, k->open[i].node).seq);
    for (int i = 0; i < k->nmix; i++)
      fprintf(out, " %s %s#%d", mixes[k->mix[i].kind], k->mix[i].mod >= 0 ? c->classes[k->mix[i].mod].name : "?",
              elab_point_of(c, k->mix[i].node).seq);
    fputc('\n', out);
  }
  /* each class entity, where a header makes it */
  for (int i = 0; i < r->nhdr; i++)
    if (r->hdr[i].want == LR_NEW)
      fprintf(out, "entity %s: owner %s leaf %s\n", lr_class_name(c, r->hdr[i].cls), lr_class_name(c, r->hdr[i].owner), r->hdr[i].leaf);
  if (r->nhist || r->nregion > 1) lr_run_points(c);
  for (int k = 1; k < r->nregion; k++)   /* the first statement of region 0 each other region's load may run on (lr_rta) */
    r->rentry[k] == LR_NEVER ? fprintf(out, "region %d: never\n", k) : r->rentry[k] == LR_POST ? fprintf(out, "region %d: entered post\n", k) : fprintf(out, "region %d: entered #%d\n", k, r->rentry[k]);
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a == LR_KEY_RUNS) {   /* only the forms that run the program's code */
      if (h->n && h->v[h->n - 1].vis != ELAB_NO)
        fprintf(out, "form #%d runs code%s\n", elab_point_of(c, h->b).seq, h->v[h->n - 1].vis == ELAB_YES && !h->v[h->n - 1].may ? "" : " (maybe)");
      continue;
    }
    if (lr_key_memo(h->a)) continue;
    if (h->a == LR_KEY_VIS) fprintf(out, "visibility in #%d:", elab_point_of(c, h->b).seq);
    else if (h->a == LR_KEY_OPAQUE) fprintf(out, "opaque %s:", h->b >= 2 ? c->classes[h->b - 2].name : "main");
    else if ((h->a == LR_KEY_CONST || h->a == LR_KEY_AUTO) && h->b < 0)
      fprintf(out, "%s #<Class:%s>::%s:", h->a == LR_KEY_AUTO ? "autoload" : "const", lr_class_name(c, -h->b - 2), h->name);
    else if (h->a == LR_KEY_AUTO)   /* a registration, keyed by its owner as a constant is */
      fprintf(out, "autoload %s%s%s:", h->b >= 2 ? c->classes[h->b - 2].name : "", h->b >= 2 ? "::" : "", h->name);
    else if (h->a < LR_MAIN) fprintf(out, "%s%s%s%s:", vars[-2 - h->a], h->b >= 2 ? c->classes[h->b - 2].name : "",
                                h->b >= 2 ? "::" : h->b == 0 && h->a == -2 - (int)ELAB_CONST ? "?::" : "", h->name);
    else fprintf(out, "%s%s%s:", h->a == LR_MAIN ? "main" : c->classes[h->a].name, h->b ? "." : "#", h->name);
    for (int j = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      fprintf(out, " %s#%d%s%s%s", kinds[v->kind], elab_point_of(c, v->node).seq, v->may ? " may" : "", v->nil ? " nil" : "",
              v->unplaced ? " unplaced" : v->absent ? " absent" : "");
      if (v->body) {   /* a method body's (LrDef.body): its extent, from that body's first statement on */
        lr_run_points(c);
        fprintf(out, " in def#%d", elab_point_of(c, v->body).seq);
        int from = lr_def_from(r, v->body);   /* (0: a body lr_rta did not record, whose extent opens anywhere) */
        from == LR_NEVER ? fputs(" from=never", out) : from == LR_POST ? fputs(" from=post", out) : from ? fprintf(out, " from=#%d", from) : fputs(" from=?", out);
      }
      if (v->kind == LR_DEF && !v->body && h->a >= LR_MAIN && v->node < r->n && elab_method_versions(c, h->name) > 1)   /* lr_rta */
        lr_def_from(r, v->node) == LR_NEVER ? fputs(" runs=never", out) : lr_def_from(r, v->node) == LR_POST ? fputs(" runs=post", out) : fprintf(out, " runs=#%d", lr_def_from(r, v->node));
      if (v->kind == LR_ALIAS && v->target) {   /* the version the alias takes, as the query answers it */
        const LrDef *d = NULL;
        int o = elab_method_at(c, h->a, v->target, h->b, elab_point_of(c, v->node), &d);
        if (o == ELAB_YES && d) fprintf(out, " (%s: %s#%d)", v->target, kinds[d->kind], elab_point_of(c, d->node).seq);
        else fprintf(out, " (%s: %s)", v->target, o == ELAB_NO ? "none" : "unknown");
      }
      if (h->a == LR_KEY_VIS) fprintf(out, " %s", v->vis < 5 ? words[v->vis] : "?");
      else if (v->kind != LR_WRITE && v->kind != LR_OPAQUE && v->vis != SP_VIS_PUBLIC) fprintf(out, " %s", v->vis == SP_VIS_PRIVATE ? "private" : "protected");
    }
    if (h->a >= LR_MAIN)   /* what a query from a method body gets: as of the load phase's end */
      fprintf(out, " end=%s", (const char *[]){ "no", "yes", "unknown" }[elab_method_at(c, h->a, h->name, h->b, (LoadPoint){ -1, -1, -1 }, NULL)]);
    if (h->open) fputs(" open", out);
    fputc('\n', out);
  }
  /* a history with two versions or more: each one's interval, up to the
     next version or the region's end, and the versions its own name
     reaches over it (elab_method_span; idle: no statement in it may run
     code of the program's); the versions of the name in every history;
     whether the program names it */
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    int nv = 0;
    for (int j = 0; h->a >= LR_MAIN && j < h->n; j++) nv += lr_is_version(&h->v[j]);
    if (nv < 2) continue;
    fprintf(out, "versions %s%s%s:", h->a == LR_MAIN ? "main" : c->classes[h->a].name, h->b ? "." : "#", h->name);
    for (int j = 0, k = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      if (!lr_is_version(v)) continue;
      LoadPoint p = elab_point_of(c, v->node), end;
      int e = elab_version_end(c, h->a, h->name, h->b, v->node, &end);
      fprintf(out, "%s %s#%d", k++ ? "," : "", kinds[v->kind], p.seq);
      if (e == ELAB_UNKNOWN || p.region < 0) { fputs("..?", out); continue; }
      ElabWindow w = { p, e == ELAB_YES ? end : (LoadPoint){ p.region, r->rend[p.region] }, e == ELAB_YES, 0, 0 };
      if (e == ELAB_YES) fprintf(out, "..#%d", end.seq);
      else fputs("..end", out);
      const LrDef *d[4];
      int idle = 0, nd = lr_span(c, h->a, h->name, h->b, &w, d, 4, &idle, 0);
      fputs(" seen=", out);
      for (int q = 0; q < nd && q < 4; q++)
        if (d[q]) fprintf(out, "%s%s#%d", q ? "|" : "", kinds[d[q]->kind], elab_point_of(c, d[q]->node).seq);
        else fprintf(out, "%snone", q ? "|" : "");
      if (nd < 0) fputs("unknown", out);
      if (nd >= 0 && idle) fputs(" idle", out);
    }
    fprintf(out, "; %d of the name%s\n", elab_method_versions(c, h->name), elab_version_captured(c, h->name) ? ", named" : "");
  }
  /* each body's extent (LrExt), in node order, and where the post-load phase starts */
  lr_run_points(c);
  int np;
  const int *epar = elab_node_parents(c, &np);
  fprintf(out, "post: after #%d\n", r->rend[0] - 1);
  for (int id = 0; id < r->n && id < r->cextix; id++) {
    if (!r->extix[id]) continue;
    const LrExt *e = &r->ext[r->extix[id] - 1];
    int call = e->body == LR_B_BLOCK && id < np ? epar[id] : id;
    static const char *const bk[] = { "def", "lambda", "block", "END", "region" };
    const char *nm = e->body == LR_B_DEF ? nt_str(nt, id, "name") : e->body == LR_B_BLOCK && call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
    char f[24], u[24];
    snprintf(f, sizeof f, e->from == LR_NEVER ? "never" : e->from == LR_POST ? "post" : e->from ? "#%d" : "any", e->from);
    snprintf(u, sizeof u, e->sure == LR_NEVER ? "never" : e->sure == LR_POST ? "post" : "#%d", e->sure);
    fprintf(out, "extent %s%s%s line %d: from=%s sure=%s count=%s kept=%s\n", bk[e->body], nm ? " " : "", nm ? nm : "",
            (int)nt_int(nt, e->body == LR_B_REGION ? id : call >= 0 ? call : id, "node_line", 0), f, u,
            (const char *const[]){ "zero", "once", "many" }[e->count], e->kept ? "yes" : "no");
  }
}

/* The record's visibility of each instance method at the end of the load
   phase against the class's own table (comp_method_vis), which the
   visibility pass fills after the scope walk: asked at the end of analysis
   (analyze_program), after every pass that makes or copies scopes, which the
   mixin lookup reads. */
void elab_check_visibility(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < 0 || h->b || h->a >= c->nclasses) continue;
    int rec = elab_method_vis_at(c, h->a, h->name, 0, (LoadPoint){ -1, -1, -1 }), now = comp_method_vis(&c->classes[h->a], h->name);
    if (rec < 0) continue;
    LrCheck *f = lr_family(r, "method visibility");
    f->asked++;
    if (rec == now) continue;
    f->differ++;
    if (r->shown++ < LR_CHECK_SHOW)
      fprintf(stderr, "spinel-elab-check: visibility %s#%s now=%d record=%d\n", c->classes[h->a].name, h->name, now, rec);
  }
  /* ...and of each method a class has only from a module it includes,
     against the visibility the class table finds up the class's chain */
  for (int ci = 0; ci < c->nclasses && ci + 1 < r->ncls; ci++) {
    const LrClass *k = lr_class(r, ci);
    for (int j = 0; k && j < k->nmix; j++) {
      if (k->mix[j].mod < 0 || elab_mix_on_singleton(k->mix[j].kind)) continue;
      for (int i = 0; i < r->nhist; i++) {
        const LrHist *h = &r->hist[i];
        if (h->a != k->mix[j].mod || h->b || lr_hist(r, ci, 0, h->name, 0)) continue;
        int rec = elab_method_vis_at(c, ci, h->name, 0, (LoadPoint){ -1, -1, -1 }), now = comp_method_vis_in_chain(c, ci, h->name);
        if (rec < 0) continue;
        LrCheck *f = lr_family(r, "method visibility through a mixin");
        f->asked++;
        if (rec == now) continue;
        f->differ++;
        if (r->shown++ < LR_CHECK_SHOW)
          fprintf(stderr, "spinel-elab-check: visibility %s#%s (from %s) now=%d record=%d\n", c->classes[ci].name, h->name,
                  c->classes[h->a].name, now, rec);
      }
    }
  }
}

/* The class table's entry of name in v[0..n): its kind (kinds, else 1),
   0 for none */
static int lr_table_has(char **v, const int *kinds, int n, const char *name) {
  for (int i = 0; i < n; i++) if (sp_streq(v[i], name)) return kinds ? kinds[i] : 1;
  return 0;
}

enum { LR_SF_READER, LR_SF_WRITER, LR_SF_UNDEF, LR_SF_COPY, LR_SF_ALIAS, LR_SF_VIS, LR_SF_N };

/* The fields in mask of one name on class side (cls, sg): the class
   table's (k) against the record's (s, NULL for none). A writer goes by
   its base name, and a Struct member's is the builder's, not a body's; an
   alias with another original counts 2. */
static void lr_check_name(Compiler *c, ClassInfo *k, int cls, int sg, const char *name, const ElabSurface *s, int mask) {
  const char *fam[] = { "the record's surface: readers", "the record's surface: writers", "the record's surface: undefs",
                               /* the table's are the registration's, from the record's copies
                                  (conditional-def arms by their own rule) */
                               "the record's surface: module_function copies",
                               "the record's surface: aliases",
                               "the record's surface: visibility" };
  int now[LR_SF_N] = { 0 }, rec[LR_SF_N] = { 0 }, nl = (int)strlen(name), w = nl > 1 && name[nl - 1] == '=';
  char base[256];
  snprintf(base, sizeof base, "%.*s", w ? nl - 1 : nl, name);
  if (cls >= 0) {
    now[LR_SF_READER] = !w && (sg ? comp_is_sg_reader(k, name) : comp_is_own_reader(k, name));
    now[LR_SF_WRITER] = w && (sg ? comp_is_sg_writer(k, base)
                                 : comp_is_writer(k, base) && !(k->is_struct && comp_is_reader(k, base) && !comp_is_own_reader(k, base)));
    now[LR_SF_UNDEF] = !sg && lr_table_has(k->undefs, NULL, k->nundefs, name);
    int mf = 0;   /* a module_function copy: the table keeps its instance side's privacy as the Scope's flag */
    for (int i = 0; i < c->nscopes && !mf; i++)
      mf = c->scopes[i].is_module_function && c->scopes[i].class_id == cls && sp_streq(c->scopes[i].name, name);
    /* ...or, for a copy of a method the module holds under another name or
       through an include, a class method of its own (mf_copy_entries) */
    now[LR_SF_COPY] = sg && (mf || (s && s->copy && comp_cmethod_in_class(c, cls, name) >= 0));
    int v = sg ? lr_table_has(k->cm_vis_names, k->cm_vis_kinds, k->ncm_vis, name) : lr_table_has(k->vis_names, k->vis_kinds, k->nvis, name);
    /* ...and an initialize's by its name: a public entry in the table may be
       a public section's, which those keep */
    now[LR_SF_VIS] = v ? v : (!sg && mf) || lr_kin_name(name, sg) ? SP_VIS_PRIVATE : SP_VIS_PUBLIC;
  }
  const char *old = NULL;
  for (int i = 0; i < k->naliases; i++) if (k->alias_sg[i] == sg && sp_streq(k->alias_new[i], name)) old = k->alias_old[i];
  now[LR_SF_ALIAS] = old != NULL;
  if (s && cls >= 0) {
    rec[LR_SF_READER] = s->reader; rec[LR_SF_WRITER] = s->writer; rec[LR_SF_UNDEF] = s->undef && !sg;
    rec[LR_SF_COPY] = s->copy && sg; rec[LR_SF_VIS] = s->vis > 0 ? s->vis : 0;
  }
  if (s && s->alias) rec[LR_SF_ALIAS] = old && !sp_streq(old, s->alias) ? 2 : 1;
  LoadRecord *r = c->lrec;
  for (int j = 0; j < LR_SF_N; j++) {
    if (!(mask >> j & 1) || (!now[j] && !rec[j])) continue;
    LrCheck *f = lr_family(r, fam[j]);
    f->asked++;
    if (now[j] == rec[j]) continue;
    f->differ++;
    if (r->shown++ < LR_CHECK_SHOW)
      fprintf(stderr, "spinel-elab-check: surface %s %s%s%s now=%d record=%d\n", fam[j] + sizeof "the record's surface:",
              cls == LR_MAIN ? "main" : k->name, sg ? "." : "#", name, now[j], rec[j]);
  }
}

/* The class table's own entries, as the registration leaves them (before
   a superclass's or a module's are copied in), against the record's
   surface (elab_class_surface), on every class side the record holds:
   each field of the record's names, then the table's names the record
   has no entry of, once per field. main's aliases are the Toplevel
   class's. */
void elab_check_surface(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  int tl = c->toplevel_class;
  for (int cls = LR_MAIN; cls < c->nclasses; cls++)
    for (int sg = 0; sg < 2 && lr_class(r, cls) && (cls >= 0 || tl >= 0); sg++) {
      ClassInfo *k = &c->classes[cls >= 0 ? cls : tl];
      int n;
      const ElabSurface *v = elab_class_surface(c, cls, sg, &n);
      for (int i = 0; i < n; i++) lr_check_name(c, k, cls, sg, v[i].name, &v[i], -1);
      char **ls[] = { sg ? k->sg_readers : k->own_readers, sg ? k->sg_writers : k->writers, k->undefs, NULL, k->alias_new,
                      sg ? k->cm_vis_names : k->vis_names };
      int ln[] = { sg ? k->nsg_readers : k->nown_readers, sg ? k->nsg_writers : k->nwriters, sg ? 0 : k->nundefs,
                   sg && cls >= 0 ? c->nscopes : 0, k->naliases, sg ? k->ncm_vis : k->nvis };
      for (int f = cls >= 0 ? 0 : LR_SF_ALIAS; f < LR_SF_N; f++)
        for (int i = 0; i < ln[f]; i++) {
          const Scope *sc = f == LR_SF_COPY ? &c->scopes[i] : NULL;
          if ((f == LR_SF_ALIAS && k->alias_sg[i] != sg) || (sc && !(sc->is_module_function && sc->class_id == cls))) continue;
          char nm[256];
          snprintf(nm, sizeof nm, "%s%s", f == LR_SF_COPY ? sc->name : ls[f][i], f == LR_SF_WRITER ? "=" : "");
          const LrHist *h = lr_hist(r, cls, sg, nm, 0);
          ElabSurface e;
          if (!h || !lr_surface_of(c, h, &e)) lr_check_name(c, k, cls, sg, nm, NULL, 1 << f);
        }
    }
}

void elab_free(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r) return;
  if (r->builds && sp_timing_on()) {
    char extra[64];
    snprintf(extra, sizeof extra, " builds=%d extends=%d", r->builds, r->extends);
    sp_timing_end(sp_timing_now() - r->ms, "an_elab_points", extra);
  }
  for (int i = 0; r->check && i < LR_CHECK_MAX && r->fam[i].reader; i++)
    fprintf(stderr, "spinel-elab-check: family=\"%s\" asked=%ld differ=%ld\n", r->fam[i].reader, r->fam[i].asked, r->fam[i].differ);
  lr_record_drop(r);
  for (int i = 0; i < r->cn_name.n; i++) free((char *)r->cn_name.key[i]);
  anh_free(&r->cn_name); anh_free(&r->cn_leaf); free(r->cn_cls);
  for (int i = 0; i < r->cfirst.n; i++) free(r->cfirst_cs[i].st);
  anh_free(&r->cfirst); free(r->cfirst_cs);
  free(r->plan.st); free(r->plan.at); free(r->plan.bits); free(r->plan_par); free(r->up); free(r->kd); free(r->kd_root_ids);
  free(r->plan.rend); free(r->plan.rinst); free(r->plan.ext); free(r->plan.extix); free(r->plan.rentry); free(r->plan.rmade);
  for (int i = 0; i < r->nnames; i++) free(r->names[i]);
  for (int i = 0; i < r->nreopens; i++) free(r->reopens[i]);
  for (int i = 0; i < r->nrefl; i++) free(r->refl[i]);
  for (int sg = 0; sg < 2; sg++) {
    for (int i = 0; i < r->nrefl_table[sg]; i++) free(r->refl_table[sg][i]);
    for (int i = 0; i < r->nrefl_fixed[sg]; i++) free(r->refl_fixed[sg][i]);
    free(r->refl_table[sg]); free(r->refl_fixed[sg]);
  }
  for (int i = 0; i < r->nrefl_cell; i++) free(r->refl_cell[i]);
  for (int i = 0; i < r->nrefl_capt; i++) free(r->refl_capt[i]);
  for (int i = 0; i < r->nrefl_maker; i++) free(r->refl_maker[i]);
  free(r->refl_cell); free(r->refl_capt); free(r->refl_maker);
  free(r->names); free(r->defs); free(r->reopens); free(r->refl); free(r->anon_blocks); free(r->anon_jr); free(r->auto_owner); free(r->auto_forms);
  for (int i = 0; i < r->nsrcw; i++) free(r->srcw[i].name);
  free(r->srcw);
  free(r->cs_calls);
  free(r->slot); free(r->slot_head); free(r->slotp);
  free(r->fin); free(r->fin_head);
  free(r->brings); free(r->mixwalk); free(r->hist); free(r->mixed); free(r->mby); free(r->mby_at); free(r->rclass); free(r->cref); free(r->sgm); free(r->sgchain); free(r->unset.key); free(r->unset.un); free(r->anc.at); free(r->anc.list); free(r->anc.seen); free(r->anc.walked); free(r->anc.depth); free(r->anc.up); free(r->clsmod); free(r->hhead); free(r->cls); free(r->vers); free(r->vers_head); free(r->valias); free(r->rdr); free(r->rdr_head); free(r->bform); free(r->pword); free(r->set);
  if (r->bnames) { lr_body_names_free(r->bnames); free(r->bnames); }
  for (int i = 0; i < r->nhdr; i++) free(r->hdr[i].leaf);
  free(r->hdr); free(r->hdr_head);
  free(r->st); free(r->at); free(r->bits); free(r->dscope); free(r->bown); free(r->ddef); free(r->rend); free(r->rinst); free(r->rentry); free(r->rmade); free(r->ext); free(r->extix); free(r->cread); free(r->once); free(r->nb); free(r->nb_of); free(r->nbh); free(r->nbf); free(r);
  c->lrec = NULL;
}

/* ---- the host (#9898) ----
   Code a step splices into a body once the load stage is under way is
   handed to the host, which makes it what the program's own code is at that
   point: the static class_eval text in it is grafted (sce_span), and
   at the end of the step its statements are lowered by every row that has
   run (lower_span), then the rows a span cannot be asked of run once over
   the program (lower_settle). Under the registration's walk (now), which
   reaches spliced statements next, each splice is lowered as it is made,
   and the step ends with the walk. Nothing here rebuilds anything of the whole
   program per splice: what the graft asks of the program is asked once per
   step (HostStep), and a span is lowered by a walk of its own nodes. */

void host_begin(HostStep *h, LowerCtx *lc) {
  memset(h, 0, sizeof *h);
  h->lc = lc;
}

static int host_id_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}
/* A node of the statements ids[0..n) in a shape a step before the
   registration's walk reads, one that is not a row and that no form or
   query of the walk has taken over (the precondition rule, H3-PLAN 2.4), or
   -1: an ffi declaration (desugar_ffi_library_functions,
   desugar_native_func_defs), a mixin (desugar_explicit_receiver_mixin,
   desugar_extend_enumerable), a class builder (desugar_class_new_blocks,
   desugar_inline_struct_blocks), const_get (desugar_literal_const_get,
   desugar_self_const_get, desugar_dynamic_const_get), a write through a
   constant path (desugar_constant_path_self_alias, qualify_colliding_classes),
   instance_eval (refuse_instance_eval_defs), a method_defined? guard
   (desugar_def_unless_method_defined), an alias (desugar_inherited_aliases).
   A define_method block is the program's own code, which those steps read
   where it is written: its nodes are not asked. Code spliced in the walk
   carries none. */
int host_prewalk_shape(NodeTable *nt, const int *ids, int n) {
  return host_prewalk_shape_at(nt, ids, n, 0);
}
/* flags: HPS_WALK, HPS_NO_ALIAS. */
/* ...HPS_WALK: asked of statements the walk itself splices (host_splice's
   check). There a mixin is no such shape: the walk records it where the
   statement lands (lr_fire_mixin's splice of a hook's `base.extend(M)`),
   which is what took those hooks from the pre-walk splice, and the one
   step ahead of the walk that reads a mixin a hook makes reads the hook
   where it is written (desugar_extend_enumerable,
   ee_hook_extends_enumerable).
   HPS_NO_ALIAS: an alias is no such shape, where the statements land in a
   body the rows run over: the step that reads one ahead of the walk
   (desugar_inherited_aliases) is a row too
   (desugar_body_inherited_alias_at). */
int host_prewalk_shape_at(NodeTable *nt, const int *ids, int n, int flags) {
  int in_walk = flags & HPS_WALK, no_alias = flags & HPS_NO_ALIAS;
  int nn = 0, nb = 0, ns = 0, hit = -1;
  int *all = nt_subtree_ids(nt, ids, n, &nn);
  int *blk = sp_xmalloc(sizeof(int) * (size_t)(nn + 1));
  for (int i = 0; i < nn; i++) {
    const char *nm = nt_str(nt, all[i], "name");
    int b = nt_ref(nt, all[i], "block");
    if (nt_kind(nt, all[i]) == NK_CallNode && b >= 0 && (is_define_method_name(nm) || is_define_singleton_method_name(nm)))
      blk[nb++] = b;
  }
  int *own = nb ? nt_subtree_ids(nt, blk, nb, &ns) : NULL;
  if (own) qsort(own, (size_t)ns, sizeof(int), host_id_cmp);
  for (int i = 0; i < nn && hit < 0; i++) {
    int id = all[i], rv = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (own && bsearch(&id, own, (size_t)ns, sizeof(int), host_id_cmp)) continue;
    switch (nt_kind(nt, id)) {
    case NK_CallNode:
      if (is_ffi_decl_name(nm) || (is_mixin_call(nm) && !in_walk) ||
          is_const_query_name(nm) || is_instance_eval_family(nm) ||
          (!no_alias && is_alias_method_name(nm)) || is_method_defined_query(nm) ||
          ((nt_is_const_ref_kind(nt_kind(nt, rv))) &&
           is_class_builder(nt_str(nt, rv, "name"), nm)))
        hit = id;
      break;
    case NK_AliasMethodNode:
      if (!no_alias) hit = id;
      break;
    case NK_ConstantPathWriteNode: case NK_ConstantPathOperatorWriteNode:
    case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode: case NK_ConstantPathTargetNode:
      hit = id;
      break;
    default: break;
    }
  }
  free(all); free(blk); free(own);
  return hit;
}

/* One splice is one scope: its first statement names it (lower_span). Its
   code runs in a frame of the locals `locals` (comma-joined; NULL: not
   known) but `gone`, which its class_eval text reads. */
/* The statements body[at..at + n) of owner's body, which the walk reaches
   next: lowered now, as one span, with the steps run so far. The span's
   locals are the scope's that `scope` names: the splice's own (-1: its
   first statement names it, as a hook's body is a scope of its own), or
   the body's, for a class_eval text, which runs in the body's frame. */
void host_lower_now(Compiler *c, HostStep *h, int owner, int body, int at, int n, int scope) {
  int bn = 0;
  const int *st = nt_arr(c->nt, body, "body", &bn);
  if (at + n > bn) return;
  if (h->lc->check && host_prewalk_shape_at((NodeTable *)c->nt, st + at, n, HPS_WALK | HPS_NO_ALIAS) >= 0)
    lower_say(h->lc, "host_splice", "a statement spliced in the walk carries a shape a step before the walk reads");
  int *sp = sp_xmalloc(sizeof(int) * (size_t)(2 * n + 1));
  for (int i = 0; i < n; i++) { sp[i] = st[at + i]; sp[n + i] = scope >= 0 ? scope : st[at]; }
  h->lc->span_now = 1;
  lower_span(c, h->lc, owner, body, sp, sp + n, n);
  free(sp);
}
int host_splice(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals, const char *gone) {
  n = sce_span(c, h, owner, body, at, n, locals, gone);
  int bn = 0;
  const int *st = nt_arr(c->nt, body, "body", &bn);
  if (h->now && at + n <= bn) {
    host_lower_now(c, h, owner, body, at, n, -1);
    enum_sites_after_graft(c, h, body, at, n);   /* (a builtin's Ruby implementation a spliced statement calls: its site's copy) */
    return n;
  }
  for (int i = at; i < at + n && i < bn; i++) {
    if (h->nspans + 4 > h->cspans) {
      h->cspans = h->cspans ? h->cspans * 2 : 64;
      h->spans = sp_xrealloc(h->spans, sizeof(int) * (size_t)h->cspans);
    }
    h->spans[h->nspans++] = owner;
    h->spans[h->nspans++] = body;
    h->spans[h->nspans++] = st[i];
    h->spans[h->nspans++] = st[at];
  }
  return n;
}

void host_end(Compiler *c, HostStep *h) {
  int ns = h->nspans / 4;
  int *stmts = ns ? sp_xmalloc(sizeof(int) * (size_t)ns) : NULL, *scopes = ns ? sp_xmalloc(sizeof(int) * (size_t)ns) : NULL;
  if (ns && (!stmts || !scopes)) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  /* the statements of one body, spliced one after another, are one span */
  for (int i = 0; i < h->nspans;) {
    int owner = h->spans[i], body = h->spans[i + 1], n = 0;
    while (i < h->nspans && h->spans[i] == owner && h->spans[i + 1] == body) {
      stmts[n] = h->spans[i + 2];
      scopes[n++] = h->spans[i + 3];
      i += 4;
    }
    lower_span(c, h->lc, owner, body, stmts, scopes, n);
  }
  free(stmts);
  free(scopes);
  lower_settle(c, h->lc);
  free(h->spans);
  sce_facts_free(h->sce);
  ct_macro_facts_free(h->ct);
  memset(h, 0, sizeof *h);
}

/* Does a builtin class the record holds no class for, named by constant node
   `node`, reach Object? A core class below Object does (ELAB_YES); BasicObject
   and a builtin module do not; any other name is unknown. */
static int lr_named_reach(const NodeTable *nt, int node) {
  const char *sn = nt_kind_is_constant(nt_kind(nt, node)) ? lr_written_name(nt, node) : NULL;
  if (sn && (builtin_core_class_slot(sn) == CORE_BASIC_OBJECT || is_builtin_module_name(sn))) return ELAB_NO;
  return sn && (is_builtin_class_name(sn) || is_builtin_exception_name(sn)) ? ELAB_YES : ELAB_UNKNOWN;
}

/* Where class cls's superclass chain leaves the classes the record holds:
   at Object (LR_ROOT_OBJECT), at the program's BasicObject (LR_ROOT_BASIC),
   at a module, whose instance chain has no end (LR_ROOT_MODULE), at a
   superclass the record holds no class of (LR_ROOT_NAMED, *ref the
   constant its header names: each reader reads that name its own way), or
   where the record does not know it (LR_ROOT_UNKNOWN). Each class on the
   way is first given to visit (NULL: none), whose nonzero answer ends the
   walk not known. */
enum { LR_ROOT_UNKNOWN, LR_ROOT_OBJECT, LR_ROOT_BASIC, LR_ROOT_MODULE, LR_ROOT_NAMED };
static int lr_chain_root(Compiler *c, int cls, int (*visit)(void *ud, int cls), void *ud, int *ref) {
  *ref = -1;
  for (int a = cls, g = 0; g < lr_chain_bound(c); g++) {
    if (visit && a >= 0 && visit(ud, a)) return LR_ROOT_UNKNOWN;
    if (a == LR_MAIN) return LR_ROOT_OBJECT;
    if (a < 0 || a >= c->nclasses) return LR_ROOT_UNKNOWN;
    int dn = c->classes[a].def_node;
    if (a == comp_core_class(c, CORE_BASIC_OBJECT)) return LR_ROOT_BASIC;
    if (dn >= 0 ? class_def_is_module(c->nt, dn) : is_builtin_module_name(c->classes[a].name)) return LR_ROOT_MODULE;
    if (a == cls && c->classes[a].is_builtin_const) return LR_ROOT_UNKNOWN;   /* (a path to a builtin class reads a top-level class of the leaf's name) */
    LrClass *k = lr_class(c->lrec, a);
    if (k && k->has_sup && lr_later(c, &k->sup, k->sup_ref) < 0) {   /* a builtin superclass has no class here */
      *ref = k->sup_ref;
      return LR_ROOT_NAMED;
    }
    a = lr_super(c, a);
  }
  return LR_ROOT_UNKNOWN;
}

/* Does the ancestry of class cls reach Object? A read scoped by such a class
   also looks in Object's constants, so it runs an autoload registered there
   before it raises NameError. ELAB_NO for a module and a BasicObject-rooted
   class, ELAB_UNKNOWN for a chain the record does not know. (A builtin
   superclass is read by its written name: the read of a constant asks this
   while it is made, which a read of the header's constant would enter
   again.) */
static int lr_reaches_object(Compiler *c, int cls) {
  int ref;
  switch (lr_chain_root(c, cls, NULL, NULL, &ref)) {
    case LR_ROOT_OBJECT: return ELAB_YES;
    case LR_ROOT_BASIC: case LR_ROOT_MODULE: return ELAB_NO;
    case LR_ROOT_NAMED: return lr_named_reach(c->nt, ref);
    default: return ELAB_UNKNOWN;
  }
}

/* elab_class_kernel's walk of the modules one class of the chain mixes into
   its instance side (lr_walk_one, each module once: enter): it ends where
   one brings Kernel in. That is the program's Kernel, and a module the
   record holds no class of but a core module other than Kernel (whose
   ancestors hold no Kernel; ::Kernel itself unless the program reopens it,
   a constant it cannot name). A mixin that may not run (under a condition,
   or after one that decides), and a prepend of Kernel, which is not an
   include (it puts Kernel's methods in front of the class's own), bring
   none: the call plan's cells say where an include that may not run ran
   (cplan_class_kernel). An opaque entry of a core module's mixin is the
   record's mixin at that node, which the walk reads by its side (an extend,
   or an include in `class << self`, is the singleton's), and whose hooks
   are the core's no-ops. */
typedef struct { Compiler *c; unsigned char *seen; int sure; } LrKernelWalk;
static int lr_kw_own(void *ud, int cls, int sg) {
  LrKernelWalk *x = ud;
  (void)sg;
  if (cls != lr_core(x->c->lrec, CORE_KERNEL)) return 0;
  x->sure = 1;
  return LR_W_STOP;
}
static int lr_kw_mixin(void *ud, int cls, int ref) {
  int core = -1;
  (void)cls;
  (void)elab_class_ref_at(((LrKernelWalk *)ud)->c, ref, &core);
  if (core == CORE_KERNEL) ((LrKernelWalk *)ud)->sure = 1;
  return core < 0 || core == CORE_KERNEL ? LR_W_STOP : 0;
}
static int lr_kw_skip(void *ud, int cls, const LrMixin *m) {
  Compiler *c = ((LrKernelWalk *)ud)->c;
  int core = -1;
  (void)cls;
  (void)elab_class_ref_at(c, m->ref, &core);
  return (m->kind == LR_PREPEND && core == CORE_KERNEL) || elab_mixin_may_not_run(m);
}
static int lr_kw_enter(void *ud, int mod, int depth) {
  LrKernelWalk *x = ud;
  (void)depth;
  if (mod < LR_MAIN || mod + 1 >= x->c->lrec->ncls) return 0;   /* (the walk ends at it: no record class) */
  if (!x->seen) x->seen = sp_xcalloc((size_t)x->c->lrec->ncls, 1);
  if (x->seen[mod + 1]) return 1;
  x->seen[mod + 1] = 1;
  return 0;
}
static int lr_kw_class(void *ud, int cls) {
  LrKernelWalk *x = ud;
  LrWalker w = { lr_kw_own, lr_kw_mixin, NULL, NULL, NULL, NULL, LR_TAIL_N, lr_kw_enter, lr_kw_skip };
  return lr_walk_one(x->c, &w, x, cls, 0, 0) != 0;
}
/* See analyze.h. The chain is the record's (lr_chain_root): each header's
   superclass as resolved where it stands, through constant aliases and
   paths; a superclass it holds no class of is BasicObject when the
   reference names that core class, through an alias too. Each class on it
   is walked for what it mixes in (lr_kw_class). */
int elab_class_kernel(Compiler *c, int cls) {
  LoadRecord *r = c->lrec;
  LrKernelWalk x = { c, NULL, 0 };
  int ref, core = -1, root = r && r->recorded ? lr_chain_root(c, cls, lr_kw_class, &x, &ref) : LR_ROOT_UNKNOWN;
  free(x.seen);
  if (root == LR_ROOT_NAMED) (void)elab_class_ref_at(c, ref, &core);
  return root == LR_ROOT_BASIC || core == CORE_BASIC_OBJECT ? KERN_LACKS : KERN_HAS;
}
/* See analyze.h. */
int elab_class_includes_kernel(Compiler *c, int cls) {
  LoadRecord *r = c->lrec;
  LrKernelWalk x = { c, NULL, 0 };
  int ref;
  if (r && r->recorded) (void)lr_chain_root(c, cls, lr_kw_class, &x, &ref);
  free(x.seen);
  return x.sure;
}
int elab_is_recorded(const Compiler *c) {
  return c && c->lrec && c->lrec->recorded;
}
void elab_fill_basic_roots(Compiler *c, signed char *out) {
  int n = c->nclasses;
  if (n <= 0) return;
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) { memset(out, -1, (size_t)n); return; }
  memset(out, -2, (size_t)n);
  int bo = comp_core_class(c, CORE_BASIC_OBJECT);
  int *path = sp_xmalloc((size_t)n * sizeof(int));
  for (int cls = 0; cls < n; cls++) {
    if (out[cls] != -2) continue;
    if (cls == bo) { out[cls] = 0; continue; }
    int len = 0;
    signed char res = -1;
    for (int a = cls; ; ) {
      if (a == LR_MAIN) { res = 0; break; }
      if (a < 0 || a >= n) { res = -1; break; }
      if (a == bo) { res = 1; break; }
      if (out[a] != -2) { res = out[a] == -3 ? -1 : out[a]; break; }
      out[a] = -3;
      path[len++] = a;
      int dn = c->classes[a].def_node;
      if (dn >= 0 ? class_def_is_module(c->nt, dn) : is_builtin_module_name(c->classes[a].name)) { res = 0; break; }
      if (a == cls && c->classes[a].is_builtin_const) { res = -1; break; }
      LrClass *k = lr_class(r, a);
      /* Deferred/unplaced classes writing a superclass have no recorded sup:
         leave unknown (-1) so class_is_blank_slate keeps its written-name fallback. */
      if (class_def_super(c->nt, dn) >= 0 && (!k || !k->has_sup)) { res = -1; break; }
      if (k && k->has_sup && lr_later(c, &k->sup, k->sup_ref) < 0) {
        int core = -1, t = elab_class_ref_at(c, k->sup_ref, &core);
        if (core == CORE_BASIC_OBJECT) res = 1;
        else if (core >= 0 || t >= 0) res = 0;
        else res = -1;
        break;
      }
      a = lr_super(c, a);
    }
    for (int i = 0; i < len; i++) out[path[i]] = res;
  }
  free(path);
}
/* Does a mixin of class cls's, at node in the body whose header is open, run in a reopening of cls (a body that is
   not the statement that made the class) that may run once an object of cls, or of a class below it, exists? A
   module's objects are its includers', which this does not follow: one may exist. */
static int lr_late_reopening(Compiler *c, int cls, int open, int node) {
  int made = cls >= 0 && cls < c->nclasses ? c->classes[cls].def_node : -1;
  return made >= 0 && open >= 0 && open != made &&
         (comp_class_is_module(c, &c->classes[cls]) || elab_class_live_at(c, cls, 0, elab_point_of(c, node)));
}
/* Is method version v of class cls's (sg: its singleton's; a def, an alias, an undef, ...) one no call on an object
   of cls, or of a class below it, runs ahead of: at a statement the record places, where no such object may exist yet (for a module, in the body that made
   it)? Not one a method body makes, one in a builder's block or a block run later, nor one outside a class body. */
static int lr_def_early(Compiler *c, int cls, int sg, const LrDef *v) {
  LoadRecord *r = c->lrec;
  const LrStmt *s = v->unplaced || v->body ? NULL : lr_stmt_of(r, v->node);
  if (!s || s->frame < 0 || cls >= c->nclasses) return 0;
  if (comp_class_is_module(c, &c->classes[cls])) return r->st[s->frame].node == c->classes[cls].def_node;
  return !elab_class_live_at(c, cls, sg, elab_point_of(c, v->node));
}
/* Each mixin's and each method version's early bit (LrMixin.early, LrDef.early), once, as the record is made: from the map's
   conditions of a statement (elab_point_may) and lr_rta's first instances, facts of the load phase as the record
   holds it, whatever later passes make of the calls that make an object (a `send(:new)` counts as the `new` it
   becomes) */
static void lr_early_settle(Compiler *c) {
  LoadRecord *r = elab_fresh(c);
  for (int k = LR_MAIN; k + 1 < r->ncls; k++) {
    LrClass *kc = lr_class(r, k);
    for (int j = 0; j < kc->nmix; j++)
      kc->mix[j].early = !elab_mixin_may(c, &kc->mix[j]) && !lr_late_reopening(c, k, kc->mix[j].open, kc->mix[j].node);
  }
  for (int i = 0; i < r->nhist; i++)
    for (int j = 0; r->hist[i].a >= 0 && j < r->hist[i].n; j++) {
      LrDef *v = &r->hist[i].v[j];
      if (lr_is_version(v)) v->early = (unsigned char)lr_def_early(c, r->hist[i].a, r->hist[i].b, v);
    }
  r->hgen++;
}
/* See analyze.h. */
/* ...asked of the modules a program module includes: a fact of each module, kept (LoadRecord.brings, of the record's
   histories as they stand) so that a module reached by many routes, or asked by many mixins, is walked once */
/* Does mixin m of a class, as the record holds it, possibly not run before a call on an object of the class reads
   it: under a condition, after one that decides, or in a reopening that may run after such an object exists
   (LrMixin.early)? */
int elab_mixin_may_not_run(const LrMixin *m) {
  return !m->applied || m->cond || !m->early;
}
/* elab_runs_below's walk of d's chain: the first owner with an entry of the name decides */
typedef struct { Compiler *c; const char *name; int upto; const int *nodes; int n, entry, o; } LrBelow;
static int lr_below_has(const LrBelow *b, int node) {
  for (int k = 0; k < b->n; k++) if (b->nodes[k] == node) return 1;
  return 0;
}
static int lr_below_own(void *ud, int cls, int sg) {
  LrBelow *b = ud;
  if (b->o == ELAB_UNKNOWN) return LR_W_STOP;   /* (a mixin ahead, lr_below_skip) */
  if (cls == b->upto) return LR_W_END;   /* (the holder's chain: none below it) */
  const LrHist *h = lr_hist(b->c->lrec, cls, sg, b->name, 0);
  int any = 0;
  for (int j = 0; h && j < h->n; j++) {
    if (h->v[j].kind > LR_REMOVE || h->v[j].absent) continue;
    if (h->v[j].unplaced || !h->v[j].early) { b->o = ELAB_UNKNOWN; return LR_W_STOP; }
    any = 1;
  }
  if (!any) return 0;
  const LrDef *v = NULL, *d;
  LoadPoint end = { -1, -1, -1 };
  int o = lr_own(b->c, h, NULL, end, 1, 0, &v);
  if (o == ELAB_NO) return 0;   /* (a removal: the lookup goes on) */
  if (o == LR_STOP) b->o = ELAB_STOP;
  else if (o == ELAB_YES) {
    d = v && v->kind == LR_ALIAS ? lr_alias_origin(b->c, cls, v) : v;
    b->o = d && (d->kind == LR_DEF || d->kind == LR_DEFINE_METHOD) && lr_below_has(b, d->node) ? ELAB_YES : ELAB_UNKNOWN;
  }
  else {
    /* (versions under a condition, all run before any object of d exists: the run has chosen among them by then, and
       a method that dispatches over them, a version entry, answers as CRuby does when it holds no other) */
    b->o = b->entry ? ELAB_YES : ELAB_UNKNOWN;
    for (int k = 0; k < b->n && b->o == ELAB_YES; k++) {
      int in = 0;
      for (int j = 0; j < h->n && !in; j++) in = (h->v[j].kind == LR_DEF || h->v[j].kind == LR_DEFINE_METHOD) && h->v[j].node == b->nodes[k];
      if (!in) b->o = ELAB_UNKNOWN;
    }
  }
  return LR_W_STOP;
}
/* (a mixin that may not run ahead of an object of d leaves the answer unknown where its module holds the name; the
   holder's mixins are the holder's chain) */
static int lr_below_skip(void *ud, int cls, const LrMixin *m) {
  LrBelow *b = ud;
  if (cls == b->upto) return 1;
  if (!elab_mixin_may_not_run(m)) return 0;
  ElabVersion one;
  if (m->mod < LR_MAIN || lr_chain_versions(b->c, m->mod, 0, b->name, &one, 1) != 0) b->o = ELAB_UNKNOWN;
  return 1;
}
static int lr_below_stop(void *ud, int cls, int ref) {
  (void)cls; (void)ref;
  ((LrBelow *)ud)->o = ELAB_UNKNOWN;
  return LR_W_STOP;
}
/* See analyze.h. */
int elab_runs_below(Compiler *c, int d, int upto, const char *name, const int *nodes, int n, int entry) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded || !name || d < 0 || n <= 0) return ELAB_UNKNOWN;
  LrBelow b = { c, name, upto, nodes, n, entry, ELAB_NO };
  /* (a mixin whose module may already be among the ancestors is walked as it stands, as the versions' walk does) */
  LrWalker w = { lr_below_own, lr_below_stop, NULL, NULL, NULL, NULL, LR_TAIL_N, NULL, lr_below_skip };
  int rc = lr_walk(c, &w, &b, d, 0, 0);
  return rc < 0 && b.o == ELAB_NO ? ELAB_UNKNOWN : b.o;
}
static int lr_brings_kernel(Compiler *c, int ref, int certain) {
  LoadRecord *r = c->lrec;
  int core = -1, ke = comp_core_class(c, CORE_KERNEL), m = elab_class_ref_at(c, ref, &core);
  if (core == CORE_KERNEL || (m >= 0 && m == ke)) return 1;
  if (m < 0) return core >= 0 ? 0 : -1;
  /* a module of the program: through the modules it includes, the core Kernel among them (the program need not reopen it) */
  const LrClass *k = lr_class(r, m);
  if (!k || m + 1 >= r->ncls) return 0;
  if (!r->brings || r->brings_gen != r->hgen || r->brings_n != r->ncls) {
    free(r->brings);
    r->brings = sp_xcalloc(2 * ((size_t)r->ncls + 1), 1);
    r->brings_gen = r->hgen;
    r->brings_n = r->ncls;
  }
  signed char *memo = r->brings + (certain ? r->ncls + 1 : 0);
  if (memo[m + 1]) return memo[m + 1] == 1;
  memo[m + 1] = 2;   /* (while it is asked: a module is not its own include) */
  for (int j = 0; j < k->nmix; j++)
    if ((k->mix[j].kind == LR_INCLUDE || k->mix[j].kind == LR_PREPEND) && !(certain && elab_mixin_may_not_run(&k->mix[j])) &&
        lr_brings_kernel(c, k->mix[j].ref, certain) == 1) return memo[m + 1] = 1;
  return 0;
}
int elab_mixin_certain_kernel(Compiler *c, int ref) {
  return lr_brings_kernel(c, ref, 1);
}
/* See analyze.h. */
unsigned long elab_mixin_gen(Compiler *c) {
  return c->lrec ? c->lrec->hgen : 0;
}

/* The main-scope registration a read of `name` scoped by class owner reaches
   through owner's ancestry; *open when owner's chain is not known. */
static int lr_autoload_via_object(Compiler *c, int owner, const char *name, LoadPoint at, const LrDef **d, int *open) {
  int reach = owner == LR_MAIN ? ELAB_NO : lr_reaches_object(c, owner);
  if (reach == ELAB_NO) return ELAB_NO;
  int found = lr_const_in(c, LR_MAIN, name, at, at.region < 0, 1, d, 0, LR_KEY_AUTO);
  if (reach == ELAB_UNKNOWN && found != ELAB_NO) *open = 1;
  return reach == ELAB_YES ? found : ELAB_NO;
}

/* Is version d an autoload registration (not a constant's write)? */
static int lr_registration(const Compiler *c, const LrDef *d) {
  int n = 0;
  if (d) comp_autoloads(c, d->node, &n);
  return n > 0;
}

/* The registered file a read may trigger. Presence of the file's ordinary
   constant write proves that no autoload call is left to run here. */
int elab_autoload_read(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!c->nautoloads) return 0;
  NodeKind k = nt_kind(nt, id);
  if (!nt_is_const_ref_kind(k)) return 0;
  const char *name = lr_written_name(nt, id);
  LoadPoint p = elab_point_from(c, id), at = elab_point_of(c, id);
  int par = k == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  int lexical = k == NK_ConstantReadNode && !lr_root_read(nt, id), owner = LR_MAIN, found;
  if (!lexical && par >= 0 && (owner = lr_class_ref_at(c, par, NULL)) < LR_MAIN) return 0;
  /* a constant of the name proves no file is left to run, unless a
     registration comes first on the lookup's way (an inner scope's, or the
     scope's own ahead of an ancestor's constant) */
  const LrDef *d = NULL, *e = NULL;
  int first = (lexical ? lr_const_at(c, id, name, at, &e, LR_KEY_EITHER)
                       : lr_const_in(c, owner, name, at, at.region < 0, 0, &e, 0, LR_KEY_EITHER)) != ELAB_NO &&
              lr_registration(c, e);
  if (!first && elab_const_slot_present_at(c, nt_str(nt, id, "name"), p) == ELAB_YES) return 0;
  if (lexical) {
    if (!first && lr_const_at(c, id, name, p, &d, LR_KEY_CONST) == ELAB_YES) return 0;
    d = NULL;
    found = lr_const_at(c, id, name, at, &d, LR_KEY_AUTO);
  }
  else {
    if (!first && lr_const_in(c, owner, name, p, p.region < 0, 0, &d, 0, LR_KEY_CONST) == ELAB_YES) return 0;
    d = NULL;
    found = lr_const_in(c, owner, name, at, at.region < 0, 0, &d, 0, LR_KEY_AUTO);
    if (found == ELAB_NO) found = lr_autoload_via_object(c, owner, name, at, &d, &(int){ 0 });
  }
  if (found == ELAB_NO || !d) return 0;
  const LrStmt *s = p.seq >= 0 ? &c->lrec->st[p.seq] : NULL;
  if (s && nt_ref(nt, s->node, "constant_path") == id) {
    int n; const AutoloadRegistration *a = comp_autoloads(c, d->node, &n);
    for (int k = 0; k < n; k++) if (a[k].file == s->file) return 0;
  }
  return d->scope;
}

/* Is a scoped read's registration undecidable: its scope's superclass chain
   not being known, or the scope a builtin class? CRuby looks such a read up
   in Object and runs the file before the NameError; a path to a builtin class
   with a top-level class of the leaf's name reads that class instead (also
   without an autoload), so the program layer refuses it as master does. */
int elab_autoload_scope_open(Compiler *c, int id) {
  int par = nt_ref(c->nt, id, "parent"), open = 0;
  if (!c->nautoloads || par < 0) return 0;
  int owner = lr_class_ref_at(c, par, NULL);
  LoadPoint at = elab_point_of(c, id);
  const LrDef *d = NULL;
  if (owner >= LR_MAIN) lr_autoload_via_object(c, owner, lr_written_name(c->nt, id), at, &d, &open);
  else if (lr_named_reach(c->nt, par) == ELAB_YES)
    open = lr_const_in(c, LR_MAIN, lr_written_name(c->nt, id), at, at.region < 0, 1, &d, 0, LR_KEY_AUTO) != ELAB_NO;
  return open;
}

/* Does the file of the registration in slot write its constant, under its
   owner, whenever the file runs? A write under a condition, in another file
   or under another owner does not count. */
int elab_autoload_file_defines(Compiler *c, int slot, int file) {
  LoadRecord *r = c->lrec;
  if (!r || slot < 1 || slot > r->nhist) return 0;
  const LrHist *a = &r->hist[slot - 1], *h = lr_hist(r, LR_KEY_CONST, a->b, a->name, 0);
  for (int i = 0; h && i < h->n; i++) {
    int e = h->v[i].node < r->n ? r->at[h->v[i].node] : -1;
    if (e >= 0 && r->st[e].file == file && !h->v[i].may) return 1;
  }
  return 0;
}

/* ---- Constant keys from the record (#10787) ----------------------------
   Each constant entity, a history keyed (owner, leaf) with a known owner,
   takes one key: the leaf, or, for a nested entity whose leaf another
   entity writes under another owner path (or a builtin class's leaf),
   the owner's Ruby path joined by `__`, then `__` and the leaf. This is
   qc_value_collisions' rule, run over the record's entities instead of the
   lexical writes. */
typedef struct { int h, cls_ent; char *path, *key; } LrKeyEnt;

/* The Ruby path of a constant owner (lr_const_owner's numbering), its
   segments joined by `__`; "" for main */
static void lr_owner_path(Compiler *c, int owner, char *buf, size_t n) {
  buf[0] = 0;
  int cls = owner > 0 ? owner - 2 : -owner - 2;
  if (cls < 0 || cls >= c->nclasses) return;
  /* the classes around it, out to the top level (a reopened Object's
     constants are top-level ones); a builtin's reopening gives no segment
     (`class Regexp::Syntax::V1_9_1`: Syntax__V1_9_1) */
  int chain[32], d = 0, obj = comp_core_class(c, CORE_OBJECT);
  const char *rn = NULL;   /* a class that carries its Ruby path (an aliased or rebased header): the path above it */
  for (int k = cls; k >= 0 && k != obj && d < 32; k = c->classes[k].enclosing_class) {
    if (c->classes[k].ruby_name_cache) { rn = c->classes[k].ruby_name_cache; break; }
    chain[d++] = k;
  }
  size_t o = 0;
  int head = 1;
  for (const char *p = rn; p && *p; head = 0) {
    const char *q = strstr(p, "::");
    size_t l = q ? (size_t)(q - p) : strlen(p);
    char seg[128]; snprintf(seg, sizeof seg, "%.*s", (int)l, p);
    p += l; if (q) p += 2;
    if (head && (q || d) && (builtin_class_id(seg) != 0 || is_builtin_class_name(seg) || is_builtin_module_name(seg))) continue;
    if (o + l + 3 >= n) break;
    if (o) { buf[o++] = '_'; buf[o++] = '_'; }
    memcpy(buf + o, seg, l); o += l;
  }
  for (int i = d - 1; i >= 0; i--, head = 0) {
    const char *nm = c->classes[chain[i]].name, *leaf = nm;
    if (!nm) continue;
    for (const char *q = strstr(nm, "__"); q; q = strstr(q + 2, "__")) leaf = q + 2;
    if (head && i > 0 && leaf == nm && (builtin_class_id(nm) != 0 || is_builtin_class_name(nm) || is_builtin_module_name(nm))) continue;
    size_t l = strlen(leaf);
    if (o + l + 3 >= n) break;
    if (o) { buf[o++] = '_'; buf[o++] = '_'; }
    memcpy(buf + o, leaf, l); o += l;
  }
  buf[o] = 0;
}

static int lr_write_is_class(Compiler *c, int node) {
  NodeKind k = nt_kind(c->nt, node);
  return nt_is_class_or_mod_kind(k) || class_def_builder(c->nt, node) >= 0 || class_def_record(c->nt, node) >= 0;
}

/* The node whose name a write's key goes on: a path write's target */
static int lr_key_node(const NodeTable *nt, int node) {
  switch (nt_kind(nt, node)) {
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode: return nt_ref(nt, node, "target");
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode: return node;
    default: return -1;
  }
}

static const LrHist *lr_key_hists;   /* the histories lr_key_ent_cmp sorts the entities of */
static int lr_key_ent_cmp(const void *a, const void *b) {
  const LrKeyEnt *x = a, *y = b;
  int o = strcmp(lr_key_hists[x->h].name, lr_key_hists[y->h].name);
  return o ? o : strcmp(x->path, y->path);
}

/* A rename the keys make, applied after the last ask */
typedef struct { int node; char *key; } LrKeyRename;
static void lr_key_queue(LrKeyRename **q, int *n, int *cap, int node, const char *key) {
  *q = lr_grow(*q, cap, *n, sizeof **q);
  (*q)[(*n)++] = (LrKeyRename){ node, sp_xstrdup(key) };
}

/* Is history h a path write's onto a Struct or Data holder (`Rim::LIMIT =
   v`) that a subclass of the holder writes too (an entity of the same leaf
   whose owner descends from it)? */
static int lr_holder_path_write(Compiler *c, const LrHist *h) {
  const NodeTable *nt = c->nt;
  const LoadRecord *r = c->lrec;
  int cls = h->b - 2, path = 0;
  if (cls < 0 || cls >= c->nclasses || c->classes[cls].def_node < 0 || class_def_record(nt, c->classes[cls].def_node) < 0) return 0;
  for (int v = 0; v < h->n && !path; v++) {
    NodeKind k = h->v[v].node >= 0 ? nt_kind(nt, h->v[v].node) : NK_NilNode;
    path = k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
           k == NK_ConstantPathOperatorWriteNode;
  }
  for (int i = 0; path && i < r->nhist; i++) {
    const LrHist *o = &r->hist[i];
    if (o == h || o->a != LR_KEY_CONST || o->b < 2 || !sp_streq(o->name, h->name)) continue;
    for (int k = lr_super(c, o->b - 2), d = 0; k >= 0 && d < 64; k = lr_super(c, k), d++) if (k == cls) return 1;
  }
  return 0;
}

/* The class of the program's whose Ruby name is the path p spells (a path
   through a builtin the program does not reopen, `Regexp::Syntax::Token`,
   which the record cannot step through), LR_UNKNOWN_CLASS for none */
/* ...where a relative path names a class under one of read's lexical scopes
   (`Constants::Open` in `module SQLite3`'s class Database), innermost first */
static int lr_class_by_written_path_at(Compiler *c, ElabNames *nx, int p, int read) {
  const NodeTable *nt = c->nt;
  char path[512] = "", seg[QC_MAXDEPTH + 2][128];
  int n = 0;
  for (int q = p; q >= 0 && n < QC_MAXDEPTH + 2; q = nt_kind(nt, q) == NK_ConstantPathNode ? nt_ref(nt, q, "parent") : -1) {
    NodeKind k = nt_kind(nt, q);
    if (!nt_is_const_ref_kind(k)) return LR_UNKNOWN_CLASS;
    const char *w = lr_written_name(nt, q);
    if (!w) return LR_UNKNOWN_CLASS;
    snprintf(seg[n++], sizeof seg[0], "%s", w);
  }
  for (int i = n - 1; i >= 0; i--) {
    if (path[0]) strncat(path, "::", sizeof path - strlen(path) - 1);
    strncat(path, seg[i], sizeof path - strlen(path) - 1);
  }
  LoadRecord *r = c->lrec;
  int e = read >= 0 && read < r->n ? r->at[read] : -1;
  for (int g = e >= 0 ? r->st[e].frame : -1; g >= 0 && n > 1; g = r->st[g].frame) {
    NodeKind gk = nt_kind(nt, r->st[g].node);
    if (!nt_is_class_or_mod_kind(gk)) continue;
    int ci = elab_header_class(c, r->st[g].node, NULL, NULL);
    const char *cn = ci >= 0 ? class_ruby_name(c, ci) : NULL;
    if (!cn) continue;
    char full[640]; snprintf(full, sizeof full, "%s::%s", cn, path);
    int k = lr_find_class(c, nx, 0, full, NULL);
    if (k >= 0) return k;
  }
  int nleaf = 0, leaf = LR_UNKNOWN_CLASS;
  if (path[0]) {
    int k = lr_find_class(c, nx, 0, path, NULL);
    if (k >= 0) return k;
    if (n == 1) leaf = lr_find_class(c, nx, 1, path, &nleaf);
  }
  /* a bare name (`UnicodeProperty`, found through an ancestor's module the
     record cannot place either): the one class of the program by that leaf */
  return nleaf == 1 ? leaf : LR_UNKNOWN_CLASS;
}

/* The entity a constant read names when the record cannot say whether it
   is bound yet (a write that may not have run, one in another region): the
   lookup's order, lexical scopes innermost first, then the innermost
   class's ancestors and Object's, the first history of the name with any
   write, sure or not. A scoped read (`A::X`) looks in A and its
   superclasses. NULL where none is. */
static const LrHist *lr_const_cand(Compiler *c, ElabNames *nx, int node, const char *name) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  const LrHist *h;
  if (!name) return NULL;
  if (nt_kind(nt, node) == NK_ConstantPathNode && !lr_root_read(nt, node)) {
    int par = nt_ref(nt, node, "parent"), pc = par >= 0 ? lr_class_ref_at(c, par, NULL) : LR_MAIN;
    if (pc < LR_MAIN && par >= 0) pc = lr_class_by_written_path_at(c, nx, par, node);
    for (int d = 0; pc >= LR_MAIN && d < 64; pc = pc == LR_MAIN ? LR_UNKNOWN_CLASS : lr_super(c, pc), d++)
      if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(pc), name, 0)) && h->n) return h;
    return NULL;
  }
  int e = node >= 0 && node < r->n ? r->at[node] : -1, first = LR_MAIN;
  if (e < 0) return NULL;
  if (!lr_root_read(nt, node))
    for (int g = r->st[e].frame; g >= 0; g = r->st[g].frame) {
      NodeKind k = nt_kind(nt, r->st[g].node);
      if (k == NK_SingletonClassNode) {
        int owner = lr_singleton_owner(c, g);
        if (owner && (h = lr_hist(r, LR_KEY_CONST, owner, name, 0)) && h->n) return h;
        continue;
      }
      if (!nt_is_class_or_mod_kind(k)) continue;
      int ci = elab_header_class(c, r->st[g].node, NULL, NULL);
      if (ci < 0) return NULL;
      if (first == LR_MAIN) first = ci;
      if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(ci), name, 0)) && h->n) return h;
    }
  for (int cls = first == LR_MAIN ? LR_UNKNOWN_CLASS : lr_super(c, first), d = 0; cls >= 0 && d < 64; cls = lr_super(c, cls), d++)
    if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(cls), name, 0)) && h->n) return h;
  return (h = lr_hist(r, LR_KEY_CONST, lr_const_owner(LR_MAIN), name, 0)) && h->n ? h : NULL;
}

/* A node's key (elab_const_node_key), and the name it carried then: a pass
   that renames the node later (the class half's qualifying) leaves the key
   behind */
static void lr_set_ckey(NodeTable *nt, int node, const char *key) {
  const char *n = nt_str(nt, node, "name");
  if (!n) return;
  char *was = sp_xstrdup(n);
  nt_node_set_str(nt, node, "ckey", key);
  nt_node_set_str(nt, node, "ckey_at", was);
  free(was);
}
/* The record's constant entities, sorted by leaf and then owner path, each
   value entity with its key (a class's entity has none) */
static LrKeyEnt *lr_key_entities(Compiler *c, int *pne) {
  LoadRecord *r = c->lrec;
  LrKeyEnt *es = sp_xcalloc((size_t)r->nhist + 1, sizeof *es);
  int ne = 0;
  char buf[512];
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a != LR_KEY_CONST || h->b == 0) continue;
    int cls_ent = 0;
    for (int v = 0; v < h->n; v++) if (h->v[v].node >= 0 && lr_write_is_class(c, h->v[v].node)) cls_ent = 1;
    lr_owner_path(c, h->b, buf, sizeof buf);
    es[ne++] = (LrKeyEnt){ i, cls_ent, sp_xstrdup(buf) };
  }
  lr_key_hists = r->hist;
  qsort(es, (size_t)ne, sizeof *es, lr_key_ent_cmp);
  for (int i = 0, g0 = 0, g1 = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    /* the entities of the leaf, [g0, g1): es is sorted by leaf, then path */
    if (i == g1) {
      g0 = i;
      for (g1 = i + 1; g1 < ne && sp_streq(r->hist[es[g1].h].name, h->name); g1++) ;
    }
    if (es[i].cls_ent) continue;
    int nested = es[i].path[0] != 0;
    int collide = 0, sgc = 0;
    collide = !sp_streq(es[g0].path, es[i].path) || !sp_streq(es[g1 - 1].path, es[i].path);
    /* a singleton's constant beside its class's own of the leaf */
    for (int j = g0; h->b < 0 && j < g1 && !sgc; j++) sgc = j != i && r->hist[es[j].h].b == -h->b;
    if (!collide && nested && builtin_class_id(h->name) != 0) collide = 1;
    /* a Struct or Data holder's constant a subclass also writes keeps its
       leaf: `self::NAME` in the holder's block stays a read through the
       class value (desugar_holder_block_self_const), which finds it so */
    if (collide && nested && h->b > 0 && lr_holder_path_write(c, h)) collide = 0;
    char key[640];
    if (sgc) snprintf(key, sizeof key, "%s__singleton__%s", es[i].path, h->name);
    else if (collide && nested) snprintf(key, sizeof key, "%s__%s", es[i].path, h->name);
    else snprintf(key, sizeof key, "%s", h->name);
    es[i].key = sp_xstrdup(key);
  }
  *pne = ne;
  return es;
}
/* By node, the key of the value constant a write of the record writes
   (the key elab_const_keys gives it), NULL elsewhere: an array of
   nt->count entries the caller frees with its strings */
char **elab_const_key_map(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  char **m = sp_xcalloc((size_t)nt->count + 1, sizeof *m);
  if (!r || !r->recorded) return m;
  int ne = 0;
  LrKeyEnt *es = lr_key_entities(c, &ne);
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    for (int v = 0; es[i].key && v < h->n; v++) {
      int n = h->v[v].node, kn = n >= 0 ? lr_key_node(nt, n) : -1;
      if (n >= 0 && n < nt->count && !m[n]) m[n] = sp_xstrdup(es[i].key);
      if (kn >= 0 && kn < nt->count && !m[kn]) m[kn] = sp_xstrdup(es[i].key);
    }
  }
  for (int i = 0; i < ne; i++) { free(es[i].path); free(es[i].key); }
  free(es);
  return m;
}
void elab_const_keys(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  LrKeyRename *q = NULL; int nq = 0, cq = 0;
  const NodeTable *nt = c->nt;
  ElabNames nx = {0};   /* (the classes by name, for the reads the record cannot bind: lr_const_cand) */
  int ne = 0;
  LrKeyEnt *es = lr_key_entities(c, &ne);
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    const char *key = es[i].key;
    if (!key) continue;
    for (int v = 0; v < h->n; v++) {
      int kn = h->v[v].node >= 0 ? lr_key_node(nt, h->v[v].node) : -1;
      if (kn < 0) continue;
      const char *qn = nt_str(nt, kn, "name");
      if (!qn) continue;
      if (sp_streq(qn, key)) continue;
      lr_key_queue(&q, &nq, &cq, kn, key);
    }
  }
  /* the reads: the write each resolves to, by the record, and that write's key */
  int *ent = sp_xcalloc((size_t)nt->count + 1, sizeof *ent);
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    for (int v = 0; v < h->n; v++) if (h->v[v].node >= 0 && h->v[v].node < nt->count) ent[h->v[v].node] = i + 1;
  }
  unsigned char *skip = sp_xcalloc((size_t)nt->count + 1, 1);
  int *rent = sp_xcalloc((size_t)nt->count + 1, sizeof *rent);   /* by read: the entity + 1 it names */
  if (!ent || !skip || !rent) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_ConstantPathNode) { int pa = nt_ref(nt, id, "parent"); if (pa >= 0) skip[pa] = 1; }
    else if (nt_is_class_or_mod_kind(k)) { int cp = nt_ref(nt, id, "constant_path"); if (cp >= 0) skip[cp] = 1; }
    else if (lr_key_node(nt, id) >= 0 && lr_key_node(nt, id) != id) skip[lr_key_node(nt, id)] = 1;
  }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if ((!nt_is_const_ref_kind(k)) || skip[id]) continue;
    if (id >= r->n || r->at[id] < 0) continue;   /* (no point: the name as written) */
    const LrDef *d = NULL;
    const char *nm = lr_written_name(nt, id);
    int o;
    if (k == NK_ConstantReadNode && !lr_root_read(nt, id)) o = lr_const_at(c, id, nm, elab_point_of(c, id), &d, LR_KEY_CONST);
    else {
      int par = k == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1, pc = LR_MAIN;
      LoadPoint p = elab_point_of(c, id);
      if (par >= 0) pc = lr_class_ref_at(c, par, NULL);
      o = pc < LR_MAIN ? ELAB_UNKNOWN : lr_const_in(c, pc, nm, p, p.region < 0, pc == LR_MAIN, &d, 0, LR_KEY_CONST);
    }
    if (o != ELAB_YES || !d) {
      /* a read the record cannot bind yet names the entity the lookup
         meets first (lr_const_cand) */
      const LrHist *ch = lr_const_cand(c, &nx, id, nm);
      for (int i = 0; ch && i < ne; i++)
        if (&r->hist[es[i].h] == ch) {
          if (!es[i].cls_ent && es[i].key) rent[id] = i + 1;
          if (!es[i].cls_ent && es[i].key && !sp_streq(es[i].key, nt_str(nt, id, "name") ? nt_str(nt, id, "name") : ""))
            lr_key_queue(&q, &nq, &cq, id, es[i].key);
          break;
        }
      continue;
    }
    int ei = d->node >= 0 && d->node < nt->count ? ent[d->node] - 1 : -1;
    if (ei < 0 || es[ei].cls_ent || !es[ei].key) continue;
    rent[id] = ei + 1;
    const char *rn = nt_str(nt, id, "name");
    if (rn && sp_streq(rn, es[ei].key)) continue;
    lr_key_queue(&q, &nq, &cq, id, es[ei].key);
  }
  /* the entities and the node map, kept for the slots and the readers
     that ask by node (elab_const_node_key) */
  for (int i = 0; i < r->nckey; i++) free(r->ckey[i]);
  free(r->ckey); free(r->cent); free(r->cwown);
  r->ckey = sp_xcalloc((size_t)ne + 1, sizeof *r->ckey);
  r->cent = sp_xcalloc((size_t)nt->count + 1, sizeof *r->cent);
  r->cwown = sp_xcalloc((size_t)nt->count + 1, sizeof *r->cwown);
  r->nckey = ne; r->ncent = nt->count; r->ckey_gen++;
  /* (a class's entity too: `A::B = Class.new` is on A) */
  for (int id = 0; id < nt->count; id++) {
    if (!ent[id]) continue;
    int own = r->hist[es[ent[id] - 1].h].b, kn = lr_key_node(nt, id);
    r->cwown[id] = own;
    if (kn >= 0 && kn < nt->count) r->cwown[kn] = own;
  }
  for (int i = 0; i < ne; i++) r->ckey[i] = !es[i].cls_ent && es[i].key ? sp_xstrdup(es[i].key) : NULL;
  for (int id = 0; id < nt->count; id++) {
    int ei = ent[id] - 1;
    if (ei < 0) ei = rent[id] - 1;
    if (ei < 0 || !r->ckey[ei]) continue;
    r->cent[id] = ei + 1;
    /* (and the node that carries a write's name: a path write's target) */
    int kn = ent[id] ? lr_key_node(nt, id) : -1;
    if (kn >= 0 && kn < nt->count && kn != id && !r->cent[kn]) r->cent[kn] = ei + 1;
  }

  free(rent);
  /* No node is renamed: each keeps the name the program wrote, and carries
     its slot's key beside it ("ckey", const_key_at), which a copy a later
     pass makes of the node (a method body copied into another class)
     carries too. The entities' writes and resolved reads first, then the
     ones the queue names (a candidate's read). */
  for (int id = 0; id < nt->count; id++)
    if (r->cent[id]) lr_set_ckey((NodeTable *)nt, id, r->ckey[r->cent[id] - 1]);
  for (int i = 0; i < nq; i++) { lr_set_ckey((NodeTable *)nt, q[i].node, q[i].key); free(q[i].key); }
  free(q);
  free(ent); free(skip);
  elab_names_end(&nx);
  const char **qleaves = NULL; int nql = 0, cql = 0;
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    if (!es[i].cls_ent && es[i].key && !sp_streq(es[i].key, h->name)) {
      qc_const_qual_add(c, sp_xstrdup(es[i].key));
      SP_VEC_ENSURE(qleaves, cql, nql + 1, 16);
      qleaves[nql++] = h->name;
    }
  }
  if (nql > 0) qc_value_reads(c, qleaves, nql);
  free(qleaves);
  for (int i = 0; i < ne; i++) { free(es[i].path); free(es[i].key); }
  free(es);
}

/* Does a descendant of class cls write leaf `name` as its own value
   constant? A read of `self::NAME` from cls's class method then goes by
   the run-time class (const_get_recv_class_for, the switch of
   codegen_expr.c). A class entity it writes (`class NAME`) is not one. */
int elab_const_descendant_writes(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !name || cls < 0) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (k == cls) continue;
    int anc = 0;
    for (int x = c->classes[k].parent, d = 0; x >= 0 && d < 64 && !anc; x = c->classes[x].parent, d++) anc = x == cls;
    const LrHist *h = anc ? lr_hist(r, LR_KEY_CONST, lr_const_owner(k), name, 0) : NULL;
    /* (a value's write: one elab_const_keys keyed as a value entity) */
    for (int j = 0; h && j < h->n; j++) {
      int n = h->v[j].node, ei = n >= 0 && n < r->ncent ? r->cent[n] - 1 : -1;
      if (ei >= 0 && ei < r->nckey && r->ckey[ei]) return 1;
    }
  }
  return 0;
}
/* The key of the value constant class cls (LR_MAIN for Object's own) holds
   under leaf `name`: the entity of the record's constant history of (cls,
   name), through the key elab_const_keys gave its writes; NULL for none
   (no write of it, or an entity it keyed as a class) */
const char *elab_const_owned_key(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !r->ckey || !name) return NULL;
  /* (the program's Object, reopened, writes main's constants) */
  if (cls >= 0 && cls == comp_core_class(c, CORE_OBJECT)) cls = LR_MAIN;
  const LrHist *h = lr_hist(r, LR_KEY_CONST, lr_const_owner(cls), name, 0);
  for (int j = 0; h && j < h->n; j++) {
    int n = h->v[j].node;
    int ei = n >= 0 && n < r->ncent ? r->cent[n] - 1 : -1;
    if (ei >= 0 && ei < r->nckey && r->ckey[ei]) return r->ckey[ei];
  }
  return NULL;
}
/* The class a constant write (its node or its target) puts the constant on,
   as the record found it: Object's own is the program's reopened Object.
   -2 for none: a singleton's, an owner the record does not know, Object
   not reopened. */
int elab_const_write_owner(Compiler *c, int node) {
  const LoadRecord *r = c->lrec;
  if (!r || !r->cwown || node < 0 || node >= r->ncent || r->cwown[node] <= 0) return -2;
  int cls = r->cwown[node] - 2;
  if (cls == LR_MAIN) cls = comp_core_class(c, CORE_OBJECT);
  return cls >= 0 ? cls : -2;
}
/* Does a constant write (its node or its target) put its constant on a
   singleton's table, as the record found it (`class << self; N = v`)? */
int elab_const_write_on_singleton(Compiler *c, int node) {
  const LoadRecord *r = c->lrec;
  return r && r->cwown && node >= 0 && node < r->ncent && r->cwown[node] < 0;
}
/* The key of the value constant entity node is a write of or a read
   names, as elab_const_keys found it; NULL for none (a class's, one the
   record does not bind, a node made since) */
int elab_const_keys_gen(Compiler *c) { return c->lrec ? c->lrec->ckey_gen : 0; }
const char *elab_const_node_key(Compiler *c, int node) {
  return nt_const_key(c->nt, node);
}

/* The statements of the i-th opening of class cls the record holds, in
   the order the walk reached them (-1 for one with no body); -2 past the
   last. *header: its header */
int elab_class_opening_body(Compiler *c, int cls, int i, int *header) {
  LrClass *k = c->lrec ? lr_class(c->lrec, cls) : NULL;
  if (header) *header = k && i >= 0 && i < k->nopen ? k->open[i].node : -1;
  return k && i >= 0 && i < k->nopen ? k->open[i].body : -2;
}

/* ---- what a `super` reaches, from the record ----
   The forwarding lowering asks the record, once it is made, which method the
   `super` of a def reaches: a module's `def m(...) = super` at each position
   the module has (elab_module_super_owners), a class's after its own def
   (elab_class_super_owner). A position is a class side whose ancestors hold
   the module; its chain is lr_walk's order: prepends, own, includes or
   extends, a module's own list, then the superclass. Once the walk is past
   the def asking, the first owner of the name answers: a version of the
   program's (MX_PROGRAM, its def in reach; an attr reader in *reader), a
   builtin's method read through the names layer (MX_BUILTIN), an undef (MX_NONE),
   or what the record cannot follow (MX_UNKNOWN). */

/* The builtin class cls's superclass names when the record holds no class of it (`class SI < StopIteration`),
   NULL otherwise */
static const char *lr_builtin_super(Compiler *c, int cls) {
  LrClass *k = lr_class(c->lrec, cls);
  if (!k || !k->has_sup || lr_later(c, &k->sup, k->sup_ref) >= LR_MAIN || !nt_kind_is_constant(nt_kind(c->nt, k->sup_ref))) return NULL;
  const char *bn = lr_written_name(c->nt, k->sup_ref);
  return bn && (is_builtin_class_name(bn) || is_builtin_exception_name(bn)) ? bn : NULL;
}
/* The builtin a record class (a Struct or Data builder's, or one whose superclass is such a call) inherits from, NULL for others */
static const char *lr_record_root(Compiler *c, int cls) {
  int d = cls >= 0 && cls < c->nclasses ? c->classes[cls].def_node : -1;
  int call = d < 0 ? -1 : lr_record_class(c, cls) ? class_def_record(c->nt, d) : class_def_is_record_call(c->nt, class_def_super(c->nt, d)) ? class_def_super(c->nt, d) : -1;
  return call < 0 ? NULL : class_def_record_is_data(c->nt, call) ? "Data" : "Struct";
}

/* Who mixes each module in, once per record state: for module m, the positions (class + 1) * 2 + singleton whose own mixins
   name it, in mby[mby_at[m + 1] .. mby_at[m + 2]); mby_unknown when some mixin names a module the record cannot */
static void lr_mixed_by(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (r->mby_at && r->mby_of.nhist == r->nhist && r->mby_of.ncls == r->ncls && r->mby_of.recorded == r->recorded && r->mby_of.ver == r->ver) return;
  free(r->mby); free(r->mby_at);
  int n = r->ncls + 1, total = 0, *cur = NULL;
  int *cnt = sp_xcalloc((size_t)n + 1, sizeof(int));
  r->mby_at = sp_xmalloc(sizeof(int) * ((size_t)n + 1));
  cur = sp_xmalloc(sizeof(int) * ((size_t)n + 1));
  r->mby_unknown = 0;
  r->mby = NULL;
  for (int pass = 0; pass < 2; pass++) {
    for (int k = LR_MAIN; k + 1 < r->ncls; k++) {
      LrClass *kc = lr_class(r, k);
      for (int i = 0; kc && i < kc->nmix; i++) {
        int m = lr_later(c, &kc->mix[i].mod, kc->mix[i].ref);
        if (m < LR_MAIN) {
          const char *bn = nt_kind_is_constant(nt_kind(c->nt, kc->mix[i].ref)) ? lr_written_name(c->nt, kc->mix[i].ref) : NULL;
          if (!(bn && is_builtin_module_name(bn))) r->mby_unknown = 1;
          continue;
        }
        if (!pass) cnt[m + 1]++;
        else r->mby[cur[m + 1]++] = (k + 1) * 2 + elab_mix_on_singleton(kc->mix[i].kind);
      }
    }
    if (pass) break;
    r->mby_at[0] = 0;
    for (int m = 0; m < n; m++) r->mby_at[m + 1] = r->mby_at[m] + cnt[m];
    total = r->mby_at[n];
    memcpy(cur, r->mby_at, sizeof(int) * ((size_t)n + 1));
    r->mby = sp_xmalloc(sizeof(int) * (size_t)(total ? total : 1));
  }
  free(cnt); free(cur);
  r->mby_of.nhist = r->nhist; r->mby_of.ncls = r->ncls; r->mby_of.recorded = r->recorded; r->mby_of.ver = r->ver;
}

typedef struct { Compiler *c; int mod; const char *name; int seen, ans, depth, opaque, reader; int *reach, nreach, creach; } LrSup;
static void lr_sup_reach(LrSup *s, int def) {
  for (int i = 0; i < s->nreach; i++) if (s->reach[i] == def) return;
  s->reach = lr_grow(s->reach, &s->creach, s->nreach, sizeof(int));
  s->reach[s->nreach++] = def;
}
/* the first of builtin b's ancestors from the i-th that owns the name */
static int lr_sup_builtin(const LrSup *s, const char *b, int i) {
  for (const char *a; b && (a = builtin_ancestor_at(b, i)); i++)
    if (builtin_owns_instance_method(a, s->name)) return MX_BUILTIN;
  return MX_NONE;
}
/* owner (a, sg)'s latest version of the name (NULL: none) */
static const LrDef *lr_sup_last(const LrSup *s, int a, int sg) {
  const LrHist *h = lr_hist(s->c->lrec, a, sg, s->name, 0);
  for (int j = h ? h->n - 1 : -1; j >= 0; j--)
    if (lr_is_version(&h->v[j])) return &h->v[j];
  return NULL;
}
/* version v of owner (a, sg), once the walk is past the def: 1 when it answers */
static int lr_sup_take(LrSup *s, int a, int sg, const LrDef *v) {
  for (int step = 0; v && v->kind == LR_ALIAS && v->target && step < 8; step++) {   /* an alias: its original where it stands */
    const LrDef *d = NULL;
    if (elab_method_at(s->c, a, v->target, sg, elab_point_of(s->c, v->node), &d) != ELAB_YES) d = NULL;
    v = d;
  }
  if (!v) { s->ans = MX_UNKNOWN; return 1; }
  switch (v->kind) {
    case LR_DEF: lr_sup_reach(s, v->node); s->ans = MX_PROGRAM; break;
    case LR_READER: s->reader = 1; s->ans = MX_PROGRAM; break;
    case LR_UNDEF: s->ans = MX_NONE; break;
    case LR_REMOVE: return 0;
    default: s->opaque = 1; s->ans = MX_PROGRAM; break;   /* a define_method, a writer, a copy: no def to read the shape of */
  }
  return 1;
}
/* owner (a, sg)'s own versions of the name, once the walk is past the def: 1 when they answer */
static int lr_sup_own(LrSup *s, int a, int sg) {
  const LrDef *v = lr_sup_last(s, a, sg);
  return v && lr_sup_take(s, a, sg, v);
}
/* Object's methods: main's top level and the program's reopening of Object define into one table in CRuby, the
   later def replacing the earlier, so they are one owner whose answer is the latest version of the two in the
   record's order (elab_order); where the record orders them not, it cannot say. */
static int lr_sup_object(LrSup *s) {
  int o = lr_core(s->c->lrec, CORE_OBJECT), at = LR_MAIN;
  const LrDef *vm = lr_sup_last(s, LR_MAIN, 0), *vo = o < 0 ? NULL : lr_sup_last(s, o, 0);
  if (vm && vo) {
    int ord = elab_order(s->c, vm->node, vo->node);
    if (ord == PROG_UNKNOWN) { s->ans = MX_UNKNOWN; return 1; }
    if (ord == PROG_BEFORE) vm = NULL;
    else vo = NULL;
  }
  if (vo) at = o;
  return (vm || vo) && lr_sup_take(s, at, 0, vm ? vm : vo);
}
/* is cls the program's reopening of the core class or module of that name? */
static int lr_core_reopening(Compiler *c, int cls) {
  int slot = cls >= 0 && cls < c->nclasses ? c->classes[cls].core_slot : -1;
  return slot >= 0 && comp_core_class(c, slot) == cls;
}
/* The `super` query is a visitor of the record's chain walk (lr_walk): it reads nothing before the def asking
   (s->seen) and answers at the first owner after it. */
static int lr_sup_own_step(void *ud, int cls, int sg) {
  LrSup *s = ud;
  if (++s->depth > 4 * lr_chain_bound(s->c)) { s->ans = MX_UNKNOWN; return LR_W_STOP; }
  if (cls == s->mod && !sg) { s->seen = 1; return 0; }
  if (!sg && lr_object_table(s->c, cls)) {   /* one owner, read at the reopening's step (at main's alone when Object is not reopened) */
    if (s->mod == LR_MAIN || s->mod == lr_core(s->c->lrec, CORE_OBJECT)) { s->seen = 1; return 0; }   /* (a super from Object's table leaves all of it) */
    return s->seen && (cls != LR_MAIN || lr_core(s->c->lrec, CORE_OBJECT) < 0) && lr_sup_object(s) ? LR_W_STOP : 0;
  }
  return s->seen && lr_sup_own(s, cls, sg) ? LR_W_STOP : 0;
}
static int lr_sup_mixin_step(void *ud, int cls, int ref) {   /* a builtin module (Enumerable), or one the record does not know */
  LrSup *s = ud;
  const char *bn = nt_kind_is_constant(nt_kind(s->c->nt, ref)) ? lr_written_name(s->c->nt, ref) : NULL;
  (void)cls;
  if (bn && is_builtin_module_name(bn)) {
    if (s->seen && lr_sup_builtin(s, bn, 0) == MX_BUILTIN) { s->ans = MX_BUILTIN; return LR_W_STOP; }
  }
  else if (s->seen) { s->ans = MX_UNKNOWN; return LR_W_STOP; }
  return 0;
}
/* a class whose chain goes on in a builtin: a core class's reopening, a record class, one naming a builtin superclass */
static int lr_sup_builtin_step(void *ud, int cls, int sg) {
  LrSup *s = ud;
  Compiler *c = s->c;
  int module = cls >= 0 && comp_class_is_module(c, &c->classes[cls]);
  const char *core = cls >= 0 && lr_core_reopening(c, cls) ? c->classes[cls].name : NULL;
  if (module) {   /* past a reopened core module's own builtin methods */
    if (!sg && s->seen && core && builtin_owns_instance_method(core, s->name)) { s->ans = MX_BUILTIN; return LR_W_STOP; }
    return 0;
  }
  const char *bsup = core ? NULL : lr_record_root(c, cls);
  if (!bsup && !core) bsup = lr_builtin_super(c, cls);
  if ((core || bsup) && !sg) {   /* the builtin's own methods, then its ancestors' */
    if (!s->seen) return LR_W_END;
    s->ans = lr_sup_builtin(s, core ? core : bsup, 0);
    return LR_W_STOP;
  }
  LrClass *k = lr_class(c->lrec, cls);
  if (!core && !bsup && k && k->has_sup && lr_later(c, &k->sup, k->sup_ref) < LR_MAIN) { s->ans = MX_UNKNOWN; return LR_W_STOP; }   /* a superclass the record does not know */
  return 0;
}
static int lr_sup_core_step(void *ud, int core);
static int lr_sup_done_step(void *ud, int cls, int sg);
static const LrWalker lr_sup_walker = { lr_sup_own_step, lr_sup_mixin_step, lr_sup_builtin_step, lr_sup_done_step, lr_sup_core_step, lr_sup_mixin_step, LR_TAIL_N, NULL };
/* a core class's own table, right after the program's reopening of it (lr_walk's tail) */
static int lr_sup_core_step(void *ud, int core) {
  LrSup *s = ud;
  if (!s->seen) return LR_W_END;
  if (!builtin_owns_instance_method(core_class_name(core), s->name)) return 0;
  s->ans = MX_BUILTIN;
  return LR_W_STOP;
}
/* past the core classes: nothing owns the name */
static int lr_sup_done_step(void *ud, int cls, int sg) {
  LrSup *s = ud;
  (void)cls; (void)sg;
  if (!s->seen) return LR_W_END;
  s->ans = MX_NONE;
  return LR_W_STOP;
}
/* the chain from cls (its singleton's when sg) to its end: 1 when it answers */
static int lr_sup_chain(LrSup *s, int cls, int sg) {
  int rc = lr_walk(s->c, &lr_sup_walker, s, cls, sg, 0);
  if (rc < 0) s->ans = MX_UNKNOWN;
  return rc != 0 && rc != LR_W_END;
}
/* ---- the visibility of the method an alias captured ----
   The visibility of `name` where the walk of cls's chain first finds an owner of it at the alias's point p: a
   version of the program's (its def's, or the visibility word's after it; an alias holds its original's) or a
   builtin's table (core_method_vis), the one visitor of the chain (lr_walk) that reads all of it: the program's
   classes and modules, Object's reopening and main's top level as one table, builtin mixins, a builtin
   superclass or Struct, and the core classes at the chain's end, Kernel's reopening and then Kernel's table among
   them. -1 where nothing owns it or the record cannot follow (an opaque define on the way, a superclass or a
   module it does not know, an undef). */
/* Is call node a mixin (include, prepend, extend) of builtin modules alone (`include Enumerable`)? The walk reads them
   (lr_bv_mixin), so the record's opaque entry for the call says nothing more */
static int lr_builtin_mixin_call(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, node, "name");
  int ac; const int *av = nt_call_args(nt, node, &ac);
  if (!nm || !is_mixin_call(nm) || ac == 0) return 0;
  for (int i = 0; i < ac; i++) {
    const char *bn = nt_kind_is_constant(nt_kind(nt, av[i])) ? lr_written_name(nt, av[i]) : NULL;
    if (!bn || !is_builtin_module_name(bn)) return 0;
  }
  return 1;
}
typedef struct { Compiler *c; const char *name; LoadPoint p; int vis, kvis; } LrBVis;
static int lr_bv_answer(LrBVis *b, int bits) {
  b->vis = (bits & 4) ? SP_VIS_PRIVATE : (bits & 2) ? SP_VIS_PROTECTED : SP_VIS_PUBLIC;
  return LR_W_STOP;
}
/* the latest entry of cls's history of the name before p that is no def of a reopened Kernel */
static const LrDef *lr_bv_last(const LrBVis *b, int cls) {
  const LrHist *h = cls >= LR_MAIN ? lr_hist(b->c->lrec, cls, 0, b->name, 0) : NULL;
  for (int j = h ? h->n - 1 : -1; j >= 0; j--) {
    const LrDef *v = &h->v[j];
    if (v->kind <= LR_VIS && !nt_int(b->c->nt, v->node, "kernel_def", 0) && !v->unplaced &&
        elab_cmp(elab_point_of(b->c, v->node), b->p) == PROG_BEFORE) return v;
  }
  return NULL;
}
static int lr_bv_own(void *ud, int cls, int sg) {
  LrBVis *b = ud;
  Compiler *c = b->c;
  const LrDef *d = NULL;
  const LrHist *oh = lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(cls), "", 0);
  for (int i = 0; oh && i < oh->n; i++) {   /* a define the record cannot read, that may have run before p */
    const LrDef *o = &oh->v[i];
    const char *nm = o->kind == LR_OPAQUE && o->vis == LR_OPAQUE_DEFINES ? nt_str(c->nt, o->node, "name") : NULL;
    if (!nm || !(o->unplaced || elab_cmp(elab_point_of(c, o->node), b->p) != PROG_AFTER) || lr_builtin_mixin_call(c, o->node)) continue;
    /* a literal send passes where the name it sends defines nothing */
    const char *sent = is_send_family(nm) ? call_sent_name(c->nt, o->node, NULL) : NULL;
    if (sent && !lr_defines(c->lrec, sent) && !is_method_naming_call(sent) && !visibility_of_name(sent)) continue;
    return LR_W_STOP;
  }
  if (!sg && lr_object_table(c, cls)) {   /* the reopening's and main's, one table */
    const LrDef *md = NULL, *od = NULL;
    int later = elab_main_object_later(c, b->name, b->p, 0, &md, &od);
    if (later < 0) return LR_W_STOP;
    /* an Object entry that may not have run (`if cond; class Object; public :puts; end; end`) after the last sure one is
       dropped above, and the walk would go on to Kernel's method: no answer, so the alias keeps its section's visibility */
    int oc = comp_core_class(c, CORE_OBJECT);
    const LrHist *oh = oc >= 0 ? lr_hist(c->lrec, oc, 0, b->name, 0) : NULL;
    const LrDef *sure = NULL;
    if (oh && lr_last_before(c, oh, lr_table_twin(c, oh), b->p, 0, 0, &sure) == ELAB_UNKNOWN) return LR_W_STOP;
    d = later == 1 ? md : later == 2 ? od : NULL;
    if (d && nt_int(c->nt, d->node, "kernel_def", 0)) {
      /* a def of a reopened Kernel stands at the top level (main's, private) and in Object's reopening (a copy) too: it is
         Kernel's method, read at Kernel's step (lr_bv_core) if no other entry of the one table is the later */
      const LrDef *m2 = lr_bv_last(b, LR_MAIN), *o2 = lr_bv_last(b, lr_core(c->lrec, CORE_OBJECT));
      int ord = m2 && o2 ? elab_order(c, m2->node, o2->node) : PROG_BEFORE;
      b->kvis = od && nt_int(c->nt, od->node, "kernel_def", 0) ? od->vis : -1;
      if (ord == PROG_UNKNOWN) return LR_W_STOP;
      d = m2 && (!o2 || ord == PROG_AFTER) ? m2 : o2;
    }
    if (!d) return 0;
    if (d->kind == LR_UNDEF || d->kind == LR_REMOVE) return LR_W_STOP;
    b->vis = d->vis;
    return LR_W_STOP;
  }
  const LrHist *h = lr_hist(c->lrec, cls, sg, b->name, 0);
  int o = lr_own(c, h, cls >= 0 ? lr_table_twin(c, h) : NULL, b->p, b->p.region < 0, 1, &d);
  if (o == ELAB_NO) return 0;
  if (o == ELAB_YES && d) b->vis = d->vis;
  return LR_W_STOP;
}
static int lr_bv_mixin(void *ud, int cls, int ref) {   /* a builtin module (Enumerable), or one the record does not know */
  LrBVis *b = ud;
  const char *bn = nt_kind_is_constant(nt_kind(b->c->nt, ref)) ? lr_written_name(b->c->nt, ref) : NULL;
  int v;
  (void)cls;
  if (!bn || !is_builtin_module_name(bn)) return LR_W_STOP;
  return (v = core_method_vis(bn, b->name, 0, NULL)) > 0 ? lr_bv_answer(b, v) : 0;
}
static int lr_bv_builtin(void *ud, int cls, int sg) {   /* a class whose chain goes on in a builtin */
  LrBVis *b = ud;
  Compiler *c = b->c;
  int module = cls >= 0 && comp_class_is_module(c, &c->classes[cls]), v;
  const char *core = cls >= 0 && lr_core_reopening(c, cls) ? c->classes[cls].name : NULL;
  if (module) return !sg && core && (v = core_method_vis(core, b->name, 0, NULL)) > 0 ? lr_bv_answer(b, v) : 0;
  const char *bsup = core ? NULL : lr_record_root(c, cls);
  if (!bsup && !core) bsup = lr_builtin_super(c, cls);
  if ((core || bsup) && !sg) return (v = core_method_vis(core ? core : bsup, b->name, 1, NULL)) > 0 ? lr_bv_answer(b, v) : LR_W_STOP;
  LrClass *k = lr_class(c->lrec, cls);
  return !core && !bsup && k && k->has_sup && lr_later(c, &k->sup, k->sup_ref) < LR_MAIN ? LR_W_STOP : 0;   /* a superclass the record does not know */
}
static int lr_bv_core(void *ud, int core) {   /* a core class's own table, right after the program's reopening of it */
  LrBVis *b = ud;
  int v = core_method_vis(core_class_name(core), b->name, 0, NULL);
  if (core == CORE_KERNEL && b->kvis >= 0) {   /* the def of a reopened Kernel, where Object's table has no other */
    b->vis = b->kvis;
    return LR_W_STOP;
  }
  return v > 0 ? lr_bv_answer(b, v) : 0;
}
static int lr_bv_done(void *ud, int cls, int sg) { (void)ud; (void)cls; (void)sg; return LR_W_STOP; }
static int lr_bv_unsure(void *ud, int cls, int ref) { (void)ud; (void)cls; (void)ref; return LR_W_STOP; }
static const LrWalker lr_bv_walker = { lr_bv_own, lr_bv_mixin, lr_bv_builtin, lr_bv_done, lr_bv_core, lr_bv_unsure, LR_TAIL_N, NULL };
/* See the declaration at lr_method: the visibility (SP_VIS_*) of the method `name` that alias node's class cls finds where it runs, -1 for none */
static int lr_original_vis(Compiler *c, int cls, const char *name, int node) {
  LrBVis b = { c, name, elab_point_of(c, node), -1, -1 };
  return lr_walk(c, &lr_bv_walker, &b, cls, 0, 0) < 0 ? -1 : b.vis;
}
static void lr_sup_out(LrSup *s, int **reach, int *nreach, int *reader, int *opaque) {
  *reach = s->reach; *nreach = s->nreach; *reader = s->reader; *opaque = s->opaque;
}
int elab_module_super_owners(Compiler *c, int holder, const char *name, int **reach, int *nreach, int *reader, int *opaque) {
  LoadRecord *r = c->lrec;
  int mod = elab_header_class(c, holder, NULL, NULL), bits = 0;
  *reach = NULL; *nreach = 0; *reader = 0; *opaque = 0;
  if (!r || !r->recorded || mod < LR_MAIN) return 1 << MX_UNKNOWN;
  lr_mixed_by(c);
  LrSup s = { c, mod, name, 0, MX_NONE, 0, 0, 0, NULL, 0, 0 };
  LrClass *mk = lr_class(r, mod);
  if (r->mby_unknown || (mk && mk->unheld)) bits |= 1 << MX_UNKNOWN;   /* (a mixin of a module the record cannot name, or onto an object, may be this one) */
  /* the positions: the class sides that mix mod in, directly or through a module that holds it (a subclass's chain
     passes the same segment, so it answers as its superclass does) */
  int n = (c->nclasses > r->ncls ? c->nclasses : r->ncls) + 2;   /* (classes registered after the walk are positions the record does not hold) */
  unsigned char *holds = sp_xcalloc((size_t)n, 1), *pos = sp_xcalloc((size_t)(2 * n), 1);
  int *work = sp_xmalloc(sizeof(int) * (size_t)n), nw = 0;
  holds[mod + 1] = 1; work[nw++] = mod;
  while (nw > 0) {
    int h = work[--nw];
    for (int i = h + 2 <= r->ncls + 1 ? r->mby_at[h + 1] : 0, e = h + 2 <= r->ncls + 1 ? r->mby_at[h + 2] : 0; i < e; i++) {
      int p = r->mby[i], k = p / 2 - 1, sg = p & 1;
      pos[p] = 1;
      if (!sg && k >= LR_MAIN && comp_class_is_module(c, &c->classes[k]) && !holds[k + 1]) { holds[k + 1] = 1; work[nw++] = k; }
    }
  }
  for (int k = LR_MAIN; k < c->nclasses; k++)
    for (int sg = 0; sg < 2; sg++) {
      if (!pos[(k + 1) * 2 + sg] || (!sg && k >= LR_MAIN && comp_class_is_module(c, &c->classes[k]))) continue;
      s.seen = 0; s.ans = MX_NONE; s.depth = 0;
      int got = lr_sup_chain(&s, k, sg);
      bits |= 1 << (s.seen ? (got ? s.ans : MX_NONE) : MX_UNKNOWN);   /* (a position whose chain the walk lost mod in is not read) */
    }
  free(holds); free(pos); free(work);
  lr_sup_out(&s, reach, nreach, reader, opaque);
  return bits;
}
/* The same for the `super` of a def in class cls, or (own) a call of the name on an instance of it: the chain from cls
   on, after cls's own def unless own. One answer: the bits hold a single owner. */
int elab_class_super_owner(Compiler *c, int cls, int own, const char *name, int **reach, int *nreach, int *reader, int *opaque) {
  LoadRecord *r = c->lrec;
  *reach = NULL; *nreach = 0; *reader = 0; *opaque = 0;
  if (!r || !r->recorded || cls < LR_MAIN) return 1 << MX_UNKNOWN;
  LrSup s = { c, own ? LR_UNKNOWN_CLASS : cls, name, own, MX_NONE, 0, 0, 0, NULL, 0, 0 };
  int got = lr_sup_chain(&s, cls, 0);
  lr_sup_out(&s, reach, nreach, reader, opaque);
  return 1 << (got ? s.ans : MX_NONE);
}

/* See analyze.h. */
const char *key_name(const Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  /* a class or module header the qualify pass named: the class the header
     opened, as the load record holds it (the name the class was given) */
  if (c->lrec && n >= 0 && nt_str(nt, n, "qc_name")) {
    const int *par = comp_parent_map((Compiler *)c);
    int h = n < nt->count ? par[n] : -1;
    NodeKind hk = h >= 0 ? nt_kind(nt, h) : NK_ProgramNode;
    if ((nt_is_class_or_mod_kind(hk)) && nt_ref(nt, h, "constant_path") == n) {
      int ci = elab_header_class(c, h, NULL, NULL);
      if (ci >= 0 && ci < c->nclasses && c->classes[ci].name) return c->classes[ci].name;
    }
  }
  return nt_key_name(nt, n);
}
