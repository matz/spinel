/* analyze_elab_internal.h -- shared LoadRecord structures and internal helpers
   for the load-phase elaborator translation units (analyze_elab*.c). */
#ifndef SPINEL_ANALYZE_ELAB_INTERNAL_H
#define SPINEL_ANALYZE_ELAB_INTERNAL_H

#include "analyze_internal.h"
#include "builtin_names.h"
#include "sp_strtab.h"
#include <limits.h>

/* One walked statement. top is the index of the top-level statement (or
   file root) holding it, and rank, on that one, its top-level list rank
   (elab_top_place): each file's statements in their list order, a placed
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
   reaches (lr_word_reach). whole: it runs whenever its file's top level
   does, at that top level or in a class or module body of such a statement
   (not in a branch, a loop or a block), after no statement of its list
   that may leave it early (nojump:
   a return, a break, a next, a throw, lr_jumps), which lr_stmt_dominates
   lifts to the require that loads the file. */
typedef struct { int node, file, region, top, rank, depth, frame, last, rep; unsigned char may, partial, fmay, fpartial, kept; int list, up, nrun; unsigned char runs, bmay, blk, skip, unsure, whole, nojump, inhdr; } LrStmt;

/* The extent of a body (the record's, from the record alone: syntax and lr_rta's
   own call binding, never types): the code that runs when something else does,
   a method body, a lambda or proc, a block, an END or at_exit body, a region
   loaded at no load point. A node takes the extent of the innermost body around
   it; its statement's point is what stands in for it where it has one.
   from: the first statement of region 0 it may start on (0: anywhere, LR_NEVER:
   never, LR_POST: only after the load phase: an exit handler's, an --ext-entry
   or --ext-class method's); sure: the first statement after which it has certainly run at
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

/* How deep lr_body_defines follows the calls of the methods it reads, one
   name to the next, before it answers that they may define. A def is on
   the stack once for each memo key (a cycle answers its guess), so this
   only bounds the stack: a program with packages (date, digest, time)
   runs past 64 names from one class-body call, all of which the record
   can read */
#define LR_DEFINES_DEPTH 256

/* Cached cross-region unconditional-require matrix for elab_order:
   first_req_seq[fb * nr + fa] is the earliest statement index `ev` in file
   `fb` (in `fb`'s own region) of an unconditional top-level static `require`
   or `require_relative` targeting `tf` such that `tf` cannot reach `fb`
   (no cycle / no open require) and `tf` unconditionally requires `fa` (or
   `tf == fa`). INT_MAX when no such require exists. Rebuilt at most once per
   LoadRecord build (O(nr^2 + nLoads)), making elab_req_before O(1). */
typedef struct {
  const NodeTable *nt;
  int builds, nr, nst;
  unsigned nt_ver;
  int *first_req_seq;
  /* first_site[f]: the first statement of the main region (region 0) holding
     a load that may run file f (a load in a method body stands at its def's
     statement, one of a computed path, which may name any file, at the
     statement it runs no earlier than: runs_from, and one in a file of
     another region at that file's first site), INT_MAX when none does, -1
     when one stands where the record cannot tell */
  int *first_site;
} ElabReqCache;

/* What elab_superclass_file answered of the tree as it stands (nt, ver, count, edits): of ClassNode k the file t and the
   class statement def, in slot k % 1024; of class statement def, whether elab_superclass_alone, likewise, by mod.
   hooked: elab_declaring_calls, 0 not asked yet. inh: the defs of `inherited`, definer: whether one of a definer's name
   is defined, dhook: what a def says of elab_declaring_calls (elab_defs_read, ninh -1 not read yet).
   Kept from one state of the tree to the next: heads, the class and module statements by last name, and reads, the
   constants read by last name, while no constant changes; word, whether a Symbol or a String is a mixin call's name,
   while none of them does. */
typedef struct { const char *name; int id; } ElabHead;
typedef struct { const NodeTable *nt; unsigned cver, kver[2]; int n, cap; ElabHead *v; } ElabHeadList;
typedef struct {
  const NodeTable *nt;
  unsigned ver;
  int count, hooked;
  unsigned long edits;
  struct { int k, t, def; } at[1024];
  struct { int def, alone; } of[2][1024];
  int ninh, cinh, definer, dhook;
  int *inh;
  ElabHeadList heads, reads;
  const NodeTable *wnt;
  unsigned wver;
  int word;
} ElabSuperCache;

/* The versions of a name a window holds on a class, as lr_span_live keeps them: what it was asked (vers the name's
   place in LoadRecord.vers, p0 and p1 the window, bits its side and flags), how many there are, and which */
enum { LR_SPAN_KEPT_MAX = 3 };
typedef struct { unsigned gen; int vers, cls, n; LoadPoint p0, p1; unsigned char bits; const LrDef *v[LR_SPAN_KEPT_MAX]; } LrSpanKept;
typedef struct { ElabStamp rec; unsigned vers, shape; int nclasses; long nentries; } LrSpanTableOf;   /* what they were answered from */
typedef struct { LrSpanKept *at; int n, cap; unsigned gen; LrSpanTableOf of; } LrSpanTable;
struct LoadRecord {
  LrSpanTable spans;
  unsigned char *definer;   /* per def node, lr_def_no_definer's answer + 1 (0: not asked) */
  int cdefiner;
  signed char const_set_any;   /* an_const_set_any, asked once: 1 yes, -1 no */
  unsigned ast_rec_ver, ast_rec_elab_ver;
  int ast_rec_count;
  unsigned long ast_rec_hgen;
  unsigned char ast_rec_glob;  /* bit 0: built; bit 1: global invariants ok; bit 2: mixins ok */
  SpStrIntMap ast_rec_names;   /* unrecorded instance method names -> 1 (owned keys) */
  unsigned *own_seen; int own_cap; unsigned own_mark;   /* [own_cap] the defs lr_attr_runs_own's walk has followed: those at own_mark */
  ANameHash own_defs; char own_defs_made;               /* the names of the program's defs with no receiver */
  LrStmt *st; int nst, cst;  /* the walked statements, in the order they run: seq is the index */
  int *at;                   /* [n] each node's statement; -1 under no file's root */
  int *lastin, nlastin;      /* [nlastin] by a statement list's node: the last statement the walk recorded in it, -1 for none
                                (lr_add); the walk's alone, apart from the map the call plan's frame swaps (lr_plan_swap) */
  unsigned char *bits;       /* [n] LR_* */
  int n, ncap, nregion;
  int *site_load, nsite_load; /* [nsite_load] by file: the require (a LoadNode) a file the load order places at a require that is no
                                top-level statement is entered at (elab_site_file, elab_file's nested loads); -1 for any other file */
  unsigned char *site_cut;    /* [nsite_load] by file: that require is in a rescue modifier's expression or a rescued begin's body
                                within its statement, so a raise in the file may end it there and the statement after it run */
  signed char *once; int nonce; unsigned long once_of;   /* [nonce] by node, in the call plan's frame: elab_blocks_run_at_once's answer + 1, 0 for not asked yet; of the histories at hgen once_of */
  struct ElabWalk *walk;     /* the registration's walk, while it runs (elab_walk_enter) */
  ANameHash cfirst; struct LrCallSt *cfirst_cs; int cfirst_done; ANameHash cregion; struct LrCallSt *cregion_cs;   /* the statements of region 0 that call each name outside a method body, and whether a call is elsewhere (elab_accessor_first), of the nodes below cfirst_done (lr_calls_scan) */
  ANameHash cn_name, cn_leaf; int *cn_cls, cn_n, cn_cap, cn_done;   /* the classes registered so far, each by its Ruby name and by the last segment of it, in class order (lr_walk_class_by_name) */
  unsigned ver, elab_ver;    /* the node table the map is of; elab-affecting version */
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
  unsigned char plan_par_move;   /* SPINEL_ELAB_MOVE: the frame's parents move at every node it places (lr_plan_par_fit) */
  int **par_gone, npar_gone, cpar_gone;   /* the frame's parents it has moved from, kept until the outermost frame ends (lr_plan_par_fit) */
  /* lr_call_point's last answer, under the state it was asked in */
  struct LrCallPt { int made, id, cls, plan, ok; unsigned long edits; unsigned shape; unsigned long hgen; ElabStamp st; LoadPoint p; } callpt;
  int hold_depth;            /* elab_hold nesting depth (0: not held) */
  unsigned char hold_held;   /* 1 once elab_fresh has built/latched the map for the active hold */
  unsigned char hold_dirty;  /* 1 when nodes changed/extended while held, forcing refresh after outermost release */
  unsigned long placed;      /* the nodes the registration's walk and its lookups have placed (elab_ref_memo_state) */
  /* the histories (elab_program) */
  struct { unsigned ver; unsigned long edits; int count, answer; } freeze_scan;   /* elab_may_freeze_class: 0 unknown, 1 no, 2 yes */
  int recorded;
  int frontier;              /* the statements recorded so far, in seq order: while the walk records, a query at p is complete for p.seq <= frontier (lr_ready) */
  struct ElabRec *rec;       /* the record's state while elab_program makes it */
  /* the bodies in a value the record places at their statements (lr_nested_body), by class or module node (nb_of:
     [nnb_of] the node's index in nb + 1, 0 for none): the body statements recorded placed (placed) and the visibility
     they leave (vs), which the rest, lr_body_defs, follow, whether the body is held (lr_nested_hold: recorded as an
     unplaced body is, kept when the record is made again), and the histories of the versions it recorded placed (h:
     the last in nbh, a list through next, -1 for none, each with its body), the names lr_nested_hold asks; f, nf:
     the frame facts of its placed statements (nbf[f..f+nf), LR_NF_*, lr_form_stmt) */
  struct LrNbody { int node, placed, h, f, nf; unsigned char vs, held, cond; } *nb; int nnb, cnb, *nb_of, nnb_of;
  struct LrNbodyH { int hist, body, next; } *nbh; int nnbh, cnbh;
  unsigned char *nbf; int nnbf, cnbf;
  struct HostStep *host;     /* ...and the host a walk-time form splices through (elab_walk_host) */
  struct LrEvent *ev; int nev, cev;   /* the hook events of the statements recorded and not yet left by the scope walk */
  struct LrDeferredMix *dmix; int ndmix, cdmix;   /* post-feature mixin hooks deferred until the spliced feature body finishes */
  /* Calls spliced by the walk survive a rebuild of the histories. */
  struct LrEditHook { int cls, sg, node, call; char *name; LrKind kind; } *edit_hooks;
  int nedit_hooks, cedit_hooks;
  struct LrHist *hist; int nhist, chist, *hhead, nhbuckets;   /* nhbuckets: hhead's heads, grown with the histories (lr_hist) */
  ANameHash undef_names;   /* method names with at least one LR_UNDEF in hist (keys borrowed from hist[].name) */
  ANameHash gone_names;    /* ...and with at least one LR_UNDEF or LR_REMOVE, of any class (elab_name_may_be_gone) */
  /* [ncls] main's history (Object's) and each class the walk made, a
     record class's among them (elab_rec_open). One registration makes
     after the walk (an object's singleton class, which its extends and
     defs fill) has methods the record never saw, and no entry (lr_class). */
  struct LrClass *cls; int ncls, ccls;
  SpStrSet literal_ids;  /* identifiers and literal Symbols compiled with the source */
  SpStrIntMap eval_ids;  /* name -> statements that intern it */
  struct LrEvalId { int first, next, in_call; } *eval_sites;
  int neval_sites, ceval_sites;
  char **names; int nnames, cnames;     /* the names the program defines methods by, sorted (lr_names_take) */
  struct LrSite *defs; int ndefs, cdefs; /* ...and its defs, sorted by name */
  int unread_makers;                    /* a call makes methods of names it does not say (lr_name_may_return): 0 not asked, 1 no, 2 yes */
  struct LrSite *accs; int naccs, caccs; /* ...and its attr forms' readers and writers (a writer's name with its =), sorted by name, at the form */
  struct LrSite *als; int nals, cals;    /* ...and its aliases of an old name the source spells, by the name they make, at the alias (lr_alias_old) */
  struct LrSite *dms; int ndms, cdms;    /* ...and its define_method and define_singleton_method calls of a name the source spells, sorted by name, at the call */
  unsigned char callbacks;              /* lr_callbacks_define's memo: 1 + what they may do (LR_OPAQUE_*) */
  /* ...its answer but nothing while a def is asked, read until none is
     (lr_asked_drop) under the guesses it was asked under (lr_busy_state) */
  unsigned char callbacks_asked, callbacks_busy;
  /* ...and the names it asks, in names' order, each once: those the runtime
     calls back by itself (by the name alone), picked again once names
     changes (cb_made 0: lr_name and the two places that reorder names
     reset it) */
  const char **cb_names; int ncb_names, ccb_names; unsigned char cb_made;
  unsigned char evhooks;                /* lr_event_hooks' memo: 1 no, 2 yes */
  unsigned char marshal_builtin;        /* lr_marshal_load's memo: 1 `Marshal` is the builtin module's, 2 it may not be */
  unsigned char mixin_builtin[2];       /* lr_mixes_no_file_load's: `Comparable` and `Enumerable`, opened or not, or the program's own */
  unsigned char file_load_public;       /* lr_private_file_load's memo: 1 nothing may make Kernel's load / require public, nor give a constant a value by a name the source does not spell; 2 something may */
  char **reopens; int nreopens, creopens;   /* the builtin classes and modules a header of the program reopens, sorted (lr_reopens_take) */
  char **refl; int nrefl, crefl;        /* the names a reflection reader of the source names, sorted (lr_refl_take) */
  char **body_word; int nbody_word, cbody_word, body_word_any; long body_word_nt;   /* the names a method body undefines, hides or defines, whichever class's, _any one the source does not tell; of node table version _nt - 1 (elab_side_may_undef) */
  char **refl_table[2]; int nrefl_table[2], crefl_table[2];   /* ...those a reader that answers from the table names, by the side it reports (lr_refl_sides) */
  char **refl_cell; int nrefl_cell, crefl_cell;      /* ...a respond_to? the version cells may answer */
  char **refl_capt; int nrefl_capt, crefl_capt;      /* ...a Method's maker that takes the entry, as a call */
  char **refl_maker; int nrefl_maker, crefl_maker;   /* ...a Method's maker that does not (LR_REFL_MAKER, elab_method_captured) */
  char **refl_fixed[2]; int nrefl_fixed[2], crefl_fixed[2];   /* ...the table's readers but a respond_to? or method_defined? of an instance's (elab_method_reflected's class side under an extend) */
  unsigned char refl_super_method;      /* a call that can read super_method */
  unsigned char refl_indirect_bind;  /* a bind with no visible receiver argument */
  unsigned char refl_capture_any;       /* a Method or UnboundMethod of a computed name */
  unsigned char refl_any;               /* ...and one names a name the record cannot read */
  unsigned char refl_inst_value;        /* ...or lists the instance methods of a class the run gives (lr_list_class_value_shape), by the table */
  unsigned char refl_sg_any;            /* ...or lists the singleton methods of a value (`x.singleton_methods`, `x.methods(false)`): a name of the class side, and of a module an extend mixes in (lr_singleton_mixed) */
  unsigned char refl_sg_cells;          /* ...the same, in a form that reads the class side's cells (lr_value_sg_list): those of a module an extend mixes in */
  unsigned char refl_method_query;      /* runtime-name method_defined? and its visibility variants */
  unsigned char refl_respond_query;     /* a runtime-name respond_to? on a value (lr_dynamic_respond_query): the
                                           instance side's cells, the class side's table as refl_any */
  SpStrSet const_new;                   /* the constants some write makes with a `.new` of a named class, of the
                                           const_seen nodes (lr_const_instance) */
  int const_seen;
  SpStrSet helper_sent;                 /* the `__` names a send of a literal name spells */
  unsigned char refl_cell_list;         /* ...a method list the version cells may answer, of any name (list_cells_shape's sides: 1 a class's class-side list, 2 its own instance methods'; 8 those of a class the run gives, list_own_class_value; 4 a chain's list, list_chain_shape: it answers a body's versions by their cells and the rest by the tables) */
  unsigned char names_any;              /* ...and one it defines by a name the record cannot read */
  /* ...split by its cause: a definition's (a define_method, alias_method or
     attr_* of a computed name, an eval of a String, a send of one of those),
     and a send of a computed name with arguments or a block, which may be one
     of them only where its name may be a definer's (elab_defines_unreadable) */
  unsigned char names_def_any, names_send_any;
  unsigned char plain_written;   /* lr_plain_root_written's answer plus 1, 0 until asked */
  /* names_any and nanon put aside while lr_opaque_unread asks (names_off), and the other mode's lr_*_defines answers,
     swapped in for the ask: a def's are kept under keys of their own (lr_ask_key) */
  unsigned char names_off, off_at[15];
  unsigned char names_text_any;   /* ...a class_eval of a text the first step did not read, and names_else_any another cause */
  unsigned char names_else_any;
  unsigned char names_code_any;   /* ...and another cause than an attr_* of a computed name, whose methods run no code */
  int code_ask;                   /* the asks elab_code_may_redefine made, and whether one is on: its memo keys */
  unsigned char code_asking;
  const ElabMade *more[2];        /* ...and while it is on, the names the walk's macros made, which names does not hold */
  unsigned char names_def_else;         /* ...names_def_any for another cause than a class_eval or module_eval text the first step did not read */
  /* ...the blocks of the define_methods whose name the record cannot read,
     each of which defines one method that runs that block: a call of any
     name may run one, and does what its body does (lr_anon_defines) */
  int *anon_blocks; int nanon, canon;
  /* lr_any_proc_defines' answer + 1 by its `direct`, kept for good (ap_at)
     or for the outermost ask under way (ap_ask), and its cycle's state, as
     anon_at, anon_ask, anon_busy and anon_guess are lr_anon_defines' */
  unsigned char ap_at[3], ap_ask[3], ap_busy, ap_guess;
  unsigned char anon_at[3];             /* lr_anon_defines' answer + 1 by its `direct` (0, 1, LR_DEFINES_TREE), 0 not asked yet */
  /* ...while it is asked (anon_busy), the memo answers stored (lr_version
     on an lr_key_memo key), which it takes back where they may rest on
     its guess */
  int nodes_depth;   /* lr_node_defines frames on the C stack (LR_NODES_DEPTH) */
  unsigned char anon_busy, anon_guess;   /* (the `direct` the cycle is asked with + 1, 0 when it is not, and what it is asked as) */
  /* ...lr_stored_code_defines' answer + 1 by its `direct`, and its cycle's
     state, as anon_at, anon_busy and anon_guess are lr_anon_defines' */
  unsigned char sc_at[3], sc_busy, sc_guess;
  /* lr_held_code_defines' answer + 1 by its `direct`, its ask under way
     and its guess, as sc_at, sc_busy and sc_guess are
     lr_stored_code_defines' */
  unsigned char hc_at[3], hc_busy, hc_guess;
  /* ...which of sc_at and hc_at were stored while a def was asked (bit d
     of sc_at's, 3 + d of hc_at's): kept until no def is (lr_asked_drop) */
  unsigned char at_asked;
  /* where the next ask of anon_at, sc_at and hc_at in the outermost one
     under way starts, by its `direct` (lr_floor_take), and their answers
     + 1 in it, kept while it lasts (lr_ask_keep) */
  unsigned char anon_low[3], sc_low[3], hc_low[3];
  unsigned char anon_ask[3], sc_ask[3], hc_ask[3];
  /* ...the lowest place on dask an answer read since lr_dask_read_begin
     (a yield's or a block argument's def, lr_block_def; a cycle's guess,
     lr_body_defines_as), + 1: 0 for none */
  int dask_read;
  /* the names the program's to_enum and enum_for calls give, read once
     (hc_targets: 0 not yet, 1 read, 2 one may name anything, as
     lr_held_targets reads it) */
  const char **hc_names; int nhc_names, chc_names; unsigned char hc_targets;
  /* ...and the defs lr_body_defines is asking (dask, ndask), each with its
     key, the guess an ask of it while it is asked answers (g), the lowest
     def on the stack its answer rests on such a guess of (low), the most
     the defs of its cycle above it answered (mx), whether its guess was
     read (read), and whether that guess is only its asker's, not yet known
     to be one its own cycle comes to (lent); while any is asked the memo
     answers stored are journaled too */
  struct LrDask { int def, low; const char *key; unsigned char g, mx, ahead, read, lent; } dask[LR_DEFINES_DEPTH + 2]; int ndask;
  unsigned ask_no;   /* ...and the number of the outermost ask under way (lr_ask_begin) */
  struct { int a, b; const char *name; } *anon_jr; int nanon_jr, canon_jr;
  const char *watch; char *watch_key[2];   /* ...the name a def-watching ask looks for (lr_between_redefines: lr_node_defines counts a def of it as one that defines) and its two memo keys (lr_body_defines: plain, direct), so the answers it keeps are its own */
  unsigned char watch_sg;   /* ...and whether a def of it on a receiver (`def Base.sfx`) counts too (elab_stmt_may_redefine) */
  unsigned char watch_state;   /* ...and whether a send of a computed name counts as defining (elab_stmt_sends_computed) */
  char *watch_ahead_key[2];   /* ...and the memo keys of its asks of a def the walk has not reached (lr_def_ahead: plain, direct) */
  /* the method histories by name (lr_vers_index), as of nentries entries */
  long nentries, indexed;
  unsigned char *clsmod; int clsmod_all; struct { int nhist, ncls, recorded; unsigned ver; } clsmod_of;   /* lr_class_object_modules, and the record state it is of */
  int *mixed, nmixed; struct { int nhist, ncls, recorded; unsigned ver; } mixed_of;   /* lr_mixed */
  /* lr_chain_reach's answers by class side, [2 * (cls + 1) + sg]: 0 not asked yet, 1 every class, else 2 + where in
     list the count (its k) and then the classes start, each with lr_in_ancestry_fixed's answer for it and whether
     lr_mixed has it; seen and up the walk's scratch (a class's mark when reached, a superclass's mark); ready from
     lr_mixin_dups_settle to lr_record_drop; and the record state the answers are of */
  struct LrAnc { int *at, nlist, clist, *seen, *up, mark; struct LrAncK { int k, on, mixed; } *list; unsigned char ready;
                 struct { unsigned long hgen; unsigned shape, ver; int nhist, ncls, nclasses, recorded; } of; } anc;
  /* Materialized CRuby-linearized mixin segments by class side, [2 * (cls + 1) + sg].
     Each entry holds only cls's own prepends + cls + cls's own includes/extends
     (never copying superclass suffixes, keeping memory O(N) on deep hierarchies);
     invalidated on cls's own mutation, shape/points rebuild, or via chain_gen. */
  struct LrChain *chains; int nchains;
  size_t chain_entries;
  unsigned chain_gen, chain_shape;
  unsigned mix_edits;   /* bumped at each change of a class's mixins or superclass (lr_chain_invalidate): LrClass.plain's stamp */
  unsigned *chain_mark; int chain_mark_n; unsigned chain_stamp;
  unsigned char last_def_write;   /* 1 when lr_last_before hit a definite write (for lr_const_in memo replay) */
  int *mby, *mby_at, mby_unknown; struct { int nhist, ncls, recorded; unsigned ver; } mby_of;   /* lr_mixed_by: who mixes each module in, as (class + 1) * 2 + singleton, CSR by module + 1 */
  int *rclass; struct { unsigned long hgen, nedits; unsigned shape, nver; int nclasses; } rclass_of;
  int *cref; unsigned *cref_gen, cref_cur; int ncref, ccref; struct { unsigned long hgen; unsigned shape, pgen, const_ver, par_ver; int nclasses; } cref_of;   /* [ncref] by node: elab_class_ref_at's answer - LR_BUILTIN + 1 and its core + 2, kept while cref_gen[node] == cref_cur (a clear moves cref_cur), 0 for not asked yet, and the state it is of */
  ANameHash path_w_names; struct { unsigned const_ver; int count, ndropped; unsigned char built; } path_w_of;   /* lr_path_names_none: all constant-path write/target/dropped leaf names */
  ANameHash cfo_names; struct { int builds, nhist; unsigned nt_ver; unsigned long hgen; unsigned char ready; } cfo_of;   /* lr_cfo_names: constant names with a non-main fall-out candidate */
  int *sghist_head, *sghist_next; int sghist_ncls, sghist_nhist; unsigned long sghist_hgen;   /* per-class singleton history lists for elab_singleton_made */
  unsigned char *removes; int removes_ncls, removes_nhist; unsigned long removes_hgen;   /* elab_class_removes: 1 its instance side, 2 its class side */
  struct { char name[24]; int nhist, ans; unsigned long hgen; } multi[256];   /* elab_name_has_multi's answers kept, by the name's hash */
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
  long parted;               /* LrHist.parted is of this many entries (lr_part_make), -1 for none made */
  char *prepended;   /* per class: is it a module a class or a module prepends, or one such a module brings (lr_mod_prepended)? */
  int nprepended, prepended_at;
  int *late_refl, nlate_refl, clate_refl;   /* (history, node) pairs: a method list or a presence reader that may meet the history before its first version runs (lr_late_make), which a late accessor asks of (lr_hist_late_accessor) */
  struct LrSettle *set; int nset, cset;   /* the answers recorded ahead of a later region, to recompute (lr_settle_regions) */
  unsigned char unseen;      /* elab_runs_unseen's memo: 1 no, 2 yes */
  unsigned char suspends;    /* lr_may_suspend's memo: 1 no, 2 yes */
  unsigned char consts;      /* lr_const_seen: 1 yes, 2 no, 3 body unchecked, 4 yes for method bodies only */
  struct { int node, node_next; char *name; unsigned char is_hdr; } *srcw; int nsrcw, csrcw;   /* the constant writes the source has, before any pass (elab_note_const_writes) */
  int *srcw_by_node, nsrcw_by_node;   /* [nsrcw_by_node] head index in srcw (-1: none) by node id (elab_swap_nodes) */
  /* ...by name (lr_srcw_index): each write's next of the same name, and each name's first and last write, over
     the first nsrcw_ix of them (the list only grows, and a write keeps its name) */
  int *srcw_nx, *srcw_first, *srcw_last, nsrcw_ix, csrcw_ix, csrcw_names; ANameHash srcw_names;
  int *cs_calls; int ncs_calls, ccs_calls; unsigned cs_ver; unsigned long cs_edits; unsigned char cs_built; /* unlowered literal const_set CallNodes */
  /* the value constants' entities elab_const_keys keyed: each one's canonical
     key, whether it differs from the written leaf, colliding leaf set, and by
     node, the entity + 1 a write is of or a read names (0: none, a class's, or
     a node made since); mirrored onto NodeTable.const_id[] for O(1) lookup */
  char **ckey; unsigned char *cdiffers; int nckey; int *cent; int ncent; int ckey_gen;
  ANameHash ccollide;
  ANameIndex csole; /* library leaf with one program value, by entity */
  int *cwown;   /* by constant write (and its target): its class, as lr_const_owner numbers it */
  struct LrSlot *slot; int nslot, cslot, *slot_head, slot_builds;
  struct LrSlotPoint *slotp; int nslotp, cslotp; long slot_entries;
  /* lr_const_seen's and lr_const_final's facts of every written name (lr_final_index), and what they are of */
  struct LrFinal { const char *name; int writes, headers, next; unsigned char unseen, removed, priv, hdr; } *fin; int nfin, cfin, *fin_head;
  struct { int builds, nst; long entries; const int *at; unsigned ver; unsigned long edits; } fin_of;
  unsigned char fin_calls;   /* ...1 when a remove_const names no name the record reads: no name is final */
  unsigned char fin_priv;    /* ...1 when a private_constant/public_constant/deprecate_constant names no literal */
  unsigned char fin_dyn;     /* ...1 when a send names no name the record reads (left out of fin_calls: elab_dsend_guards_consts) */
  signed char fin_guard;     /* ...elab_dsend_guards_consts' answer for this index, -1 not asked */
  /* Cached AST-scan portion of lr_plain_head_decls_ok (val: 0 uncached, 1 ok, -1 not ok). */
  struct { int builds, nst, nnames; long entries; const int *at; unsigned ver; unsigned long edits; signed char val; } plain_head_of;
  struct { const NodeTable *nt; int cnt, any; unsigned ver; unsigned long edits; ANameHash names; } taken;   /* lr_name_taken_away's: the names taken away, any for one not spelled */
  int runs_of, runs_ncls, nrun, *rend;  /* lr_run_points: the build/classes/hgen its bits are of, how many statements run code, each region's end */
  unsigned long runs_hgen;
  int *rinst;                /* ...from which statement on an object of each class may exist (lr_rta) */
  struct LrExt *ext; int *extix, next, cext, cextix;   /* the extents of the map's bodies (LrExt): [next] entries, by body node + 1 in extix[cextix]; made again with the run points (lr_run_points) */
  struct LrCRead { const char *name; int node; unsigned char opens; } *cread; int ncread;   /* ...the program's constant reads by name, where a closure's invoking calls are read (lr_const_reads), and */
  signed char creach;                                  /* ...whether the program reaches a constant past them (lr_const_reached, -1 not asked) */
  unsigned char ext_building;                          /* ...while the statements' run bits, lr_rta and lr_extents build them: a method body's version is not ordered yet (lr_version_order), and nothing reads a run point or an extent until they are done (lr_run_points) */
  signed char *walks; int walks_ncls; unsigned long walks_hgen;   /* ...by class + 1, whether #each has several versions on a chain it is on, [0] for a class with Enumerable (lr_walk_versions) */
  int *rentry;               /* ...and each region's load (all three statements of region 0) */
  int *rmade;                /* ...by class + 1, the region that makes the class, 0 for none (lr_region_classes; NULL with one region) */
  unsigned char post;        /* ...whether anything may run after the load: the program has an exit handler (an at_exit call or an END, anywhere), --ext-entry or --ext-class (lr_rta) */
  unsigned char hesc;        /* ...whether an exit handler may also run during the load: an at_exit call whose answer, the handler's Proc, is used, so that the program may call it (lr_rta) */
  signed char exit_load;     /* ...whether an exit or abort may end the load early, running the handlers before its last statement (lr_exit_in_load, -1 not asked) */
  unsigned char defs_computed;          /* ...and whether the program makes or copies a method by a computed name */
  struct LrVers *vers; int nvers, cvers, *vers_head, vers_nb;   /* vers_nb: the heads, as many as lr_vers_index made */
  struct LrValias { int hist, j, next; } *valias; int nvalias, cvalias;   /* the aliases of each name the histories hold (LrVers.alias) */
  /* the histories of each name, every class's and side's, as lr_hist makes them (lr_nix_add): a history is never
     dropped but with the record (lr_record_drop, which empties this too), so the list is never out of date, and a
     lookup along a chain reads only the entries that hold the name (lr_chain_holders) */
  struct LrNix { const char *name; int *h; int n, cap, next; } *nix; int nnix, cnix, *nix_head, nix_nb;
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
  struct LrBodyForm { const char *name, *via; int node, hdr, reach; unsigned char attr, gone, rsg; } *bform; int nbform, bform_n;
  struct LrBodyNames *bnames; int bform_pend;
  unsigned char *followed; int nfollowed;   /* [nfollowed] by class: a send of a spelled name or an alias of a class method was read there as the call it makes (elab_class_followed) */
  unsigned char *walk_unheld; int nwalk_unheld;   /* [nwalk_unheld] by node: an entry the walk asked lr_body_held of and got no for (lr_walk_missed_held) */
  /* the definer call lr_body_call_barred last read the names of (node + 1; 0: none), and whether one of them is
     implicitly private: a call's entries are asked one name at a time (lr_bform_live), and each ask read every
     name the call takes */
  int ipn_node, ipn_any;
  struct LrPWord { int node, cls, sg, side, vis, reach; unsigned char cside; } *pword; int npword, cpword;   /* the visibility words the walk made entries of that stop short of their names (lr_call), asked again once the bodies are ordered (lr_words_refine) */
  unsigned char *bown; int nbown;   /* [nbown] by node: a body's definer call every run of which defines on one class and side (lr_body_owner_fixed, set with the forms) */
  struct LrHeader *hdr; int nhdr, chdr, *hdr_head;   /* the class and module headers, in the order the walk reaches them (elab_header_class), and the class builders' calls and writes noted ahead of the walk (elab_builder_note) */
  struct LrNatDecl { int decl, cls; } *nat_decl; int nnat_decl, nat_decl_ncls;   /* sorted reverse map of ClassInfo.native_decl -> class index (lr_class_of) */
  ElabSurface *surf; int *surf_at;   /* elab_class_surface's, by class side: [2 * (cls + 1) + sg] .. [+ 1] */
  int *dscope, ndscope;      /* [ndscope] by node: the method scope the scope walk made of a def or define_method (elab_def_scope), 0 for none */
  int *ddef, nddef;          /* [nddef] by def node: a receiver-less def in an instance_eval frame, the class it defines on + 2 (LR_MAIN is -1) with bit 0 for its singleton; 0 for none (elab_def_definee) */
  int core[CORE_N];          /* every header with a core name as it registers (elab_header_opened), its index + 1; 0 before one; only Object, BasicObject, Module and Kernel are read (lr_core) */
  int ref_depth;
  unsigned long ref_asks;    /* outermost lr_class_ref_at lookup depth and ask counter (elab_ref_memo_state) */
  struct { const NodeTable *nt; int node, cnt, kind; unsigned ver; unsigned long edits; } lrbc;   /* lr_body_call single-entry cache */
  struct { const NodeTable *nt; int cnt, any, nilp; unsigned ver; unsigned long edits; ANameHash runs, defs; char **own; int nown, cown; struct LrSbxCond { const char *iv; int x; } *cond; int ncond, ccond; } sbx;   /* the stored-block index (lr_sbx) */
  struct { const NodeTable *nt; unsigned ver; int cnt, open; ANameHash roots; } lrc;         /* lr_const_root_undefined / lr_const_names_open cache */
  struct { int mod, cls, hdr, note; LoadPoint p; int copies, spliced, anc_dirty, const_dirty, fold_fail, param_writable, base_check, clone_start; unsigned char used_ck; const char *param, *biv; int bstate, blit, bframe; } feat;           /* feature-hook splicing scratch state */
  struct LrFeatDep { int cls, dep, node, append_node; char *iv; unsigned char front, unknown; } *fdep; int nfdep, cfdep;                               /* feature-hook dependency notes (lr_feat_dep_note) */
  struct LrFeatCk { int node; const char *iv; } *fck; int nfck, cfck;   /* the computed ivar names the hook being read needs checked at run time */
  struct LrFeatCkQry { unsigned char fam, want, need_tree, has_p, any_ck; int mod; const char *iv; int nchecked; unsigned comp_gen; } *fqry; int nfqry, cfqry;
  struct LrMixHook { int parent, def, mod; } *mhooks; int nmhooks, cmhooks;                                                                            /* spliced non-feature mixin hook chain (lr_fire_mixin) */
  struct {
    const NodeTable *nt;
    int count;
    unsigned fscan_gen, gen;
    int *node, *next, *head, n, cap, hcap;
  } ivw;                                                                                                                                             /* walk-safe ivar-write index (lr_feat_ivw_*) */
  struct {
    const NodeTable *nt;
    int count;
    unsigned fscan_gen;
    int *node, *next, *head, n, cap, hcap;
  } ivr;                                                                                                                                             /* walk-safe ivar-read index (lr_feat_ivr_*) */
  struct LrFeatScan {
    const NodeTable *nt;
    int count, walk_nst;
    unsigned gen, top_gen;
    int *lit_node, *lit_next, *lit_head;
    unsigned char *lit_fam;
    const char **lit_name;
    int nlit, clit, hcap;
    int *aliases, nalias, calias;
    struct LrFeatCompList {
      struct LrFeatComp { int node, site, stmt; unsigned char self_non_mod, walked; } *v;
      int n, cap, nwalked;
      int *uht, uhcap;
      unsigned gen;
    } comp[7];
    struct LrFeatCkDone { unsigned char fam, want, need_tree, has_p, any_ck; int mod; char *iv; int nchecked; unsigned comp_gen; } *done;
    int ndone, cdone;
  } fscan;                                                                                                                                           /* walk-safe reflection/send/ivar-by-name call index (lr_feat_scan_*) */
  struct {
    unsigned ivw_gen, fscan_gen;
    struct LrFeatDepBase {
      char *iv;
      int ext, ext_def, bad;
      int ivw_seen, ivset_head, ivrm_head;
      int *pend, npend, cpend;
      int *det_ivw, ndet_ivw, cdet_ivw;
      int *det_ivset, ndet_ivset, cdet_ivset;
      int *det_ivrm, ndet_ivrm, cdet_ivrm;
    } *v;
    int n, cap;
  } fdepb;                                                                                                                                           /* incremental lr_feat_dep_base cache */
  struct {
    const NodeTable *nt;
    struct LrFeatBlkFn {
      char *fn;
      int count, walk_nst;
      unsigned fscan_gen;
      int *other, nother, cother;
      int *unw_node, *unw_stmt, nunw, cunw, *uht, uhcap;
      int *own_cls, *own_node, *own_next, *own_head, nown, cown, hcap;
    } *v;
    int n, cap;
  } fblk;                                                                                                                                            /* owner-indexed block-storing call cache (lr_feat_blk_state) */
  struct {
    const NodeTable *nt;
    unsigned fscan_gen;
    int *hb, *cnt; unsigned char *ans; int n, cap;
  } fha;                                                                                                                                             /* lr_feat_hook_acts cache */
  struct {
    const NodeTable *nt;
    unsigned top_gen, fscan_gen;
    ANameHash yes, no;
  } ftop;                                                                                                                                            /* const_defined_top_level cache for lr_feat_const */
  struct {
    int *cls, *np, *hdr, *owner;
    char **name;
    int n, cap;
    unsigned long gen;       /* bumped by each change to the provisional classes */
    ANameHash names;
    int *of, of_cap;         /* by class: its entry + 1, 0 for a class with its own name */
  } prov;
  ElabReqCache req_cache;    /* cross-region unconditional-require matrix (elab_req_before / elab_loaded_after) */
  ElabSuperCache super_cache; /* (elab_superclass_file) */
  struct { unsigned long hgen; unsigned mix; int n, ans; } kern_ahead;   /* lr_kernel_ahead_somewhere memo */
  struct {
    unsigned long hgen;
    unsigned mix, shape;
    int nhist, n;
    struct LrInstSpan { int kept, n; const LrDef *v[8]; } *of;   /* [n] by class, its answer where kept (one of more than 8 versions is not) */
  } init_span;               /* elab_instance_span's answers for initialize */
  struct {
    unsigned long hgen;
    unsigned shape, pgen;
    int ncls, nodes, par, into, region, seq, n;
    unsigned char *has;
  } lr_had;                  /* lr_class_had memo */
  struct ElabUnplacedHdr *unplaced_hdr;
  int nunplaced_hdr, cunplaced_hdr;
  struct { int scanned, n, cap, *idx; } lambda_hdrs, body_hdrs;   /* elab_unplaced_header_class / reopened caches */
  struct { const NodeTable *nt; int count, ans; } def_new;        /* lr_program_defines_new memo */
  struct { unsigned edits; int n, *edge; unsigned char valid; } ver_mixed;   /* elab_version_mixed_at memo */
};

/* reg: the scope walk registers each statement as the record reaches it
   (elab_program); otherwise the record alone is rebuilt (elab_fresh) */
typedef struct ElabWalk { Compiler *c; LoadRecord *r; unsigned char *entered; int region, rank, reg, share, cut, ret; } ElabWalk;   /* ret: a file being walked may have returned at its top level by here; cut: the file being walked may end at a raise a rescue around a require takes (1), and may have by here (2): elab_file */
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
/* a: class, or -2 - ElabVar; b: singleton; nlink: the next method history
   of the same name (lr_vers_index); open: the history's end-of-load version
   may be a later one than the last the load phase surely applies
   (elab_history_open); late: lr_late_make's late bit of the history, 1
   no, 2 yes, 3 not asked;
   parted: lr_part_make's bit of the history;
   low, low_ask: the least the memo answer of a def (LR_KEY_DEFINES) can
   come to, found in the outermost ask low_ask (LoadRecord.ask_no), which
   an answer taken back leaves */
typedef struct LrHist { int a, b; unsigned hash; char *name; LrDef *v; int n, cap, next, nlink, forward_owner; unsigned char open, late, low, forwarding, ordered_remove, capture_undef, parted, hook_tell; unsigned low_ask; } LrHist;
/* sup: the superclass the first header naming one names, as resolved
   there (has_sup); LR_UNKNOWN_CLASS when it is not a class the record knows */
typedef struct LrClass { LrOpen *open; int nopen, copen; LrMixin *mix; int nmix, cmix, sup, sup_ref; unsigned char has_sup, unheld, vconst, has_extend, unrecorded;   /* unrecorded: made after the walk, holds nothing (elab_hold_singleton) */
                         int ob_n, ob_cnt; unsigned ob_ver; unsigned long ob_edits;   /* (elab_class_bodies: the table state its bodies were read at, ob_n of them) */
                         unsigned plain_at; unsigned char plain;   /* lr_mixins_plain's yes, at LoadRecord.mix_edits + 1 == plain_at */
                         int *mix_head, *mix_next, mix_buckets, mix_idx_n;   /* (lazy statement-node index into mix[] in ascending order) */
} LrClass;   /* vconst: a header in a value wrote its constant (lr_nested_header) */   /* unheld: the module is mixed onto a receiver the record holds no class of (an object, `o.extend M`) */
/* LR_NEW: a header's entity names a new class; LR_BUILTIN: it reopens a
   builtin, the class registration names (LrHeader.want) */
enum { LR_MAIN = -1, LR_UNKNOWN_CLASS = -2, LR_LATER = -3, LR_NEW = -4, LR_BUILTIN = -6 };
enum { LR_CORE_KEY0 = -(1 << 24) };
/* the histories that are not a method's or a variable's: a frame's bare
   visibility words, keyed by the frame's node; the code a class's body ran
   that the record cannot follow, keyed as a constant owner; and whether a
   definition form runs code of the program's, keyed by its node (vis: the
   answer, lr_form_runs); whether a def's body defines or writes anything
   when it runs, keyed by the def (vis: the answer, lr_body_defines); and
   whether the record holds a def in a method body as the version that
   body makes, keyed by the def (vis: the answer, lr_body_held) */
enum { LR_KEY_VIS = -5, LR_KEY_OPAQUE = -6, LR_KEY_RUNS = -7, LR_KEY_DEFINES = -8,
       LR_KEY_CONST = -2 - ELAB_CONST,   /* a constant's history, keyed as the variables' (ElabVar) are */
       LR_KEY_HELD = -11 };
/* What code the record cannot follow may do, kept in its opaque entry's
   vis, and what a method body may do when it runs (lr_body_defines): 0
   nothing; LR_OPAQUE_WRITES, only write a variable (an instance variable,
   a global, a class variable), as an attr's method (LR_READER, LR_WRITER)
   or a def whose body does no more; LR_OPAQUE_DEFINES, anything (a send,
   an eval, a mixin a pass made, a program method that may define, one the
   record cannot pin). Only the defining ones may supply a method
   (lr_unordered_supply). */
enum { LR_OPAQUE_WRITES = 1, LR_OPAQUE_DEFINES };
enum { LR_STOP = ELAB_STOP };
/* A reflection lookup asks which entries the table holds. A repeated
   visibility word alone leaves the search to the next owner. */
enum { LR_ENTRY_VIS = 2 };
enum { LR_SHADOW = 1, LR_MIXIN_STOPS = 2, LR_AFTER_MAIN = 4, LR_PREPENDS_ONLY = 8 };
enum { LR_TAIL_N = 6 };
enum { LR_W_STOP = 1, LR_W_END = 2 };
typedef struct LrMixinPath {
  const LrMixin *edge;
  struct LrMixinPath *outer;
  int guarded, owner;
} LrMixinPath;
typedef struct LrWalker {
  LrMixinPath **path;  /* optional: the edges into this owner, lost in a flattened chain */
  int (*own)(void *ud, int cls, int sg);
  int (*mixin)(void *ud, int cls, int ref);
  int (*builtin)(void *ud, int cls, int sg);
  int (*done)(void *ud, int cls, int sg);
  int (*core)(void *ud, int core);
  int (*unsure)(void *ud, int cls, int ref);
  int tail_end;
  int (*skip)(void *ud, int cls, const LrMixin *m);   /* a mixin to leave out of the walk (NULL: none) */
  int (*phase)(void *ud);   /* optional walk phase (0 or 1) keyed beside mod in seen (NULL: single phase) */
  int object_step;   /* with no core: a superclass step into main's table is Object's step (lr_walk_object), not main's own alone */
  int builtin_sg;    /* builtin ends only a singleton's chain: a mixin's module, walked as an instance chain, never asks
                        it, so a chain's cached entries serve where a reopened builtin module is among them */
  const char *name;  /* own does nothing for an owner with no history of name: the walk passes over such owners
                        (lr_chain_holders, lr_mixin_quiet); NULL: every owner is asked */
} LrWalker;
typedef struct { Compiler *c; int mod; const char *name; int seen, ans, depth, opaque, reader; int *reach, nreach, creach; } LrSup;

/* Internal helpers defined in analyze_elab.c */
LoadRecord *lr_get(Compiler *c);
LoadRecord *elab_fresh(Compiler *c);
const LrStmt *lr_form_facts(Compiler *c, int node, const LrStmt *s, LrStmt *buf);
const LrStmt *lr_form_stmt(Compiler *c, int node, LrStmt *buf);
int lr_bown_core(int owner);
int lr_core(const LoadRecord *r, int k);
int lr_key_memo(int a);
void *lr_grow(void *v, int *cap, int n, size_t sz);
LrHist *lr_hist(LoadRecord *r, int a, int b, const char *name, int make);
LrClass *lr_class(LoadRecord *r, int cls);
const char *lr_written_name(const NodeTable *nt, int cp);
int lr_class_of(Compiler *c, const LrDef *d, int *core);
int lr_reopened(const LoadRecord *r, const char *name);
int lr_later(Compiler *c, int *cls, int ref);
int lr_root_read(const NodeTable *nt, int node);
int lr_class_ref_at(Compiler *c, int node, int *core);
int lr_may_header_ref(Compiler *c, int node);
int lr_find_class(Compiler *c, ElabNames *nx, int leaf, const char *name, int *n);
int lr_over_write_runs(Compiler *c, const LrHist *h);
int lr_kin_name(const char *name, int sg);
int lr_const_owner(int cls);
int lr_singleton_owner(Compiler *c, int f);
int lr_object_as_main(Compiler *c, int cls);
int lr_object_has_from_start(const char *name);
int lr_object_chain(Compiler *c, int cls);
int lr_is_version(const LrDef *v);
int lr_def_from(const LoadRecord *r, int d);
int lr_repeat_holds(const LoadRecord *r, const NodeTable *nt, LoadPoint p, int q);
int lr_stmt_repeats(const LoadRecord *r, const NodeTable *nt, LoadPoint p);
int lr_super(Compiler *c, int cls);
int lr_chain_bound(Compiler *c);
int lr_mixed_before(Compiler *c, const LrMixin *m, LoadPoint p, int late, int may);
int lr_mixin_class(Compiler *c, LrMixin *m);
const LrHist *lr_table_twin(Compiler *c, const LrHist *h);
int lr_own(Compiler *c, const LrHist *h, const LrHist *t, LoadPoint p, int late, int vis, const LrDef **out);
int lr_search_own(Compiler *c, int cls, int sg, const char *name, LoadPoint p, int late, int vis, const LrDef **out, int *unsure, unsigned how);
int lr_search_one(Compiler *c, int cls, int sg, const char *name, int mod, LoadPoint p, int late, int vis, const LrDef **out, int depth, int *unsure, unsigned how);
int lr_builtin_mod_id(int id);
const char *lr_builtin_mixin_name(int id);
int lr_builtin_mixin_lacks(const char *bn, const char *name);
const char *lr_unreopened_builtin_mixin_ref(Compiler *c, int ref);
int lr_sg_tail_of(Compiler *c, int cls, int tail[LR_TAIL_N]);
int lr_sg_tail_end(const char *name);
int lr_core_reopening(Compiler *c, int cls);
int lr_object_table(Compiler *c, int cls);
int lr_walk(Compiler *c, const LrWalker *w, void *ud, int cls, int sg, int depth);
int lr_word_gated(Compiler *c, const LrDef *d);
int lr_ready(Compiler *c, LoadPoint p);
int lr_jumps(const NodeTable *nt, int node);   /* may node leave the body it is in early (a return, a break, a throw)? */
int lr_may_not_have_run(Compiler *c, const LrDef *v, LoadPoint p);
void lr_run_points(Compiler *c);
int lr_span(Compiler *c, int cls, const char *name, int sg, const ElabWindow *w, const LrDef **out, int cap, int *idle, int every);
int lr_record_class(Compiler *c, int cls);
int lr_defines(const LoadRecord *r, const char *name);
int lr_const_in(Compiler *c, int cls, const char *name, LoadPoint p, int late, int top, const LrDef **out, int depth, int key);
int lr_cref_step(const Compiler *c, int g, int hc, int *switched);
int lr_const_at(Compiler *c, int node, const char *name, LoadPoint p, const LrDef **out, int key);
const char *lr_class_name(Compiler *c, int cls);
int lr_surface_of(Compiler *c, const LrHist *h, ElabSurface *s);
void lr_open_make(Compiler *c);
const char *lr_builtin_super(Compiler *c, int cls);
const char *lr_record_root(Compiler *c, int cls);
void lr_mixed_by(Compiler *c);
int lr_sup_chain(LrSup *s, int cls, int sg);

/* Internal helpers defined in analyze_elab_check.c / analyze_elab_const.c */
LrCheck *lr_family(LoadRecord *r, const char *reader);
void lr_node_desc(Compiler *c, int id, char *buf, size_t sz);
void lr_check_map(Compiler *c, const int *was, const unsigned char *wbits);
void lr_check_class_ref(Compiler *c, int node, int ci);
char *lr_dump_text(Compiler *c);
void lr_check_walked(Compiler *c, const char *walked);
int lr_class_by_written_path_at(Compiler *c, ElabNames *nx, int p, int read);

#endif
