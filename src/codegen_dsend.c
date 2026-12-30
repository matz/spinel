/* codegen_dsend.c -- the run-time method table of a send by a name the run
   gives (lib/sp_dsend.h, lib/sp_dsend.c).

   A send by a run-time name (desugar_dynamic_send) is a switch over the
   name's symbol with a case per candidate method name, each case the call
   of that name on the receiver: the C of the site grows with the names the
   program defines. The table holds those calls once for the program
   instead. For each class, and for each name a send may reach (dt_names),
   it has a row where the class's answer differs from its superclass's: the
   direct-send entry of the method the name selects (emit_method_dsend_entry),
   an attribute's thunk, an undef that ends the lookup, or the visibility a
   guarded presence answers at run time. A second chain holds the class
   methods. A send then keeps its case only for a name some row of which
   needs the site (NEEDS_SITE: a builtin's name, a shape the entry declines,
   a value no table class holds), and hands every other name to
   sp_dsend_dyn.

   The table is used from DT_AUTO_NAMES names a send may reach, where the
   sends' cases make the table's C the smaller (dt_cases_favor_table), or
   where SPINEL_DSEND=table is set at compile time; elsewhere the generated
   C is the switch it was. */

#include <stdlib.h>
#include "codegen_internal.h"
#include "repr.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "codegen_call_arms.h"
#include "builtin_names.h"
#include "analyze.h"

/* the row flags of lib/sp_dsend.h */
enum { DT_F_UNDEF = 1, DT_F_GUARDED = 2, DT_F_NEEDS_SITE = 4, DT_F_ARITY = 8 };

/* what class k answers for one name on one side */
enum { DT_NONE, DT_FN, DT_ATTR, DT_SITE };
typedef struct {
  unsigned char kind;    /* DT_* */
  unsigned char vis;     /* the visibility mask (1 public, 2 protected, 4 private) */
  unsigned char guarded; /* present while the presence cells say so (a row of its own) */
  unsigned char w;       /* an attribute's writer */
  short amin, amax;
  int mi;                /* the method scope, DT_FN */
  const char *fn;        /* the entry's C name, DT_FN */
} DtAns;
/* a name's status */
enum { DTS_TABLE = 1, DTS_SITE, DTS_EXCLUDED };

static struct {
  int built, used;
  int nnames;
  const char **names;
  unsigned char *status; /* [nnames] DTS_* */
  DtAns **ans;           /* [nnames]: [nclasses * 2] (side 1 the class methods), NULL where no class answers */
  int mm;                /* the index of method_missing among names, -1 for none */
  ANameHash idx;         /* the names, by their index */
} g_dt = { .mm = -1 };

/* The direct-send entry of method mi, emitted under a probe: a refusal
   inside its defaults leaves the method to the site. */
static const char *dt_entry(Compiler *c, int mi, int cls, int *amin, int *amax) {
  Buf pre = {0, 0, 0};
  ArmProbe ap;
  arm_probe_begin(c, &ap, &pre);
  const char *volatile fn = NULL;
  if (setjmp(g_unsup.recover) == 0) fn = cls >= 0 ? emit_method_dsend_entry_cls(c, mi, cls, amin, amax) : emit_method_dsend_entry(c, mi, amin, amax);
  else { fn = NULL; arm_probe_dropped(&ap); }
  arm_probe_end(c, &ap, fn != NULL);
  /* (an entry whose binding left statements for its caller has no caller to put them) */
  if (pre.len) fn = NULL;
  free(pre.p);
  return fn;
}

/* What class k answers for name n on side (0 its instances, 1 its class
   methods). */
static DtAns dt_answer(Compiler *c, int k, const char *n, int side) {
  DtAns a;
  memset(&a, 0, sizeof a);
  a.mi = -1;
  CplanSendRow row;
  cplan_send_row(c, k, n, side, &row);
  int bit = core_bit_of_vis(row.vis);
  a.vis = (unsigned char)(bit > 0 ? bit : 1);
  a.guarded = (unsigned char)row.guarded;
  if (row.kind == CP_SEND_NONE) return a;
  if (row.kind == CP_SEND_SITE) { a.kind = DT_SITE; return a; }
  if (row.kind == CP_SEND_ATTR) {
    ClassInfo *ki = &c->classes[k];
    /* A Struct or Data member has no ivar thunk. A class with no
       instances has no emitted layout. */
    if (side || ki->is_struct || ki->is_data || ki->no_instance) { a.kind = DT_SITE; return a; }
    a.kind = DT_ATTR;
    a.w = (unsigned char)row.writer;
    a.amin = a.amax = (short)row.writer;
    return a;
  }
  int fmi = row.mi;
  int amin = 0, amax = 0;
  /* (a method no reached code calls has no function: a send the analysis
     lets reach it keeps its case, whose default raised for it; nor has a
     class method copied away into each subclass that calls it) */
  const char *fn = fmi >= 0 && scope_written(c, &c->scopes[fmi]) && !comp_scope_copied_away(c, fmi)
                       ? dt_entry(c, fmi, side ? k : -1, &amin, &amax) : NULL;
  if (!fn) { a.kind = DT_SITE; return a; }
  a.kind = DT_FN;
  a.mi = fmi;
  a.fn = fn;
  a.amin = (short)amin;
  a.amax = (short)amax;
  return a;
}

/* Do class k's and its superclass's answers say the same (no row)? */
static int dt_same(const DtAns *a, const DtAns *p) {
  if (a->kind == DT_NONE) return p->kind == DT_NONE && !a->guarded && !p->guarded;
  if (a->guarded || p->guarded || a->kind != p->kind) return 0;
  if (a->kind == DT_FN) return a->mi == p->mi && a->vis == p->vis && sp_streq(a->fn, p->fn);
  return 0;   /* (an attribute's thunk is its class's; a site's row is each class's) */
}

/* The parent of class k on the table's chain, -1 at the top. */
static int dt_parent(Compiler *c, int k) {
  int p = c->classes[k].parent;
  return p >= 0 && p < c->nclasses ? p : -1;
}

/* May the answer to name n change as the program runs: some class's method of it is defined again, undefined, removed or
   given another visibility, or is defined where a call may run ahead of it? */
static int dt_name_varies(Compiler *c, const char *n) {
  return elab_method_replaced(c, n) || elab_method_late(c, n) || elab_method_vis_varies(c, n) || elab_name_has_undef(c, n);
}
/* Does the row a of such a name on class k (its class object, side 1) hold no longer than some call may run? A row holds
   one method for good, where the call a case makes asks which is in force. Where the record cannot tell k's whole chain
   (a mixin in a method body, whose methods' rows are guarded ones), a name no more than late is there from the start
   where the class its method is of has it from its first instance on, with none of the name above to run till then. */
static int dt_row_moves(Compiler *c, int k, const char *n, int side, const DtAns *a) {
  if (side) return a->kind != DT_NONE;
  if (elab_instance_settled(c, k, n, a->kind != DT_NONE)) return 0;
  if (elab_method_replaced(c, n) || elab_method_vis_varies(c, n) || elab_name_has_undef(c, n)) return 1;
  if (a->kind == DT_NONE) return 0;
  int of = a->mi >= 0 ? c->scopes[a->mi].class_id : k, up = of >= 0 ? dt_parent(c, of) : -1;
  CplanSendRow above;
  return of < 0 || !elab_instance_has(c, of, n) || (up >= 0 && cplan_send_row(c, up, n, 0, &above));
}

static void dt_build(Compiler *c) {
  if (g_dt.built) return;
  g_dt.built = 1;
  int nn = c->dt_names.n, ncls = c->nclasses;
  int has_mm = 0;
  for (int s = 0; s < c->nscopes && !has_mm; s++) has_mm = c->scopes[s].name && sp_streq(c->scopes[s].name, "method_missing");
  g_dt.nnames = nn + (has_mm && !anh_has(&c->dt_names, "method_missing"));
  g_dt.names = sp_xcalloc((size_t)g_dt.nnames + 1, sizeof *g_dt.names);
  for (int i = 0; i < nn; i++) g_dt.names[i] = c->dt_names.key[i];
  if (g_dt.nnames > nn) g_dt.names[nn] = "method_missing";
  g_dt.mm = -1;
  if (has_mm)
    for (int i = 0; i < g_dt.nnames && g_dt.mm < 0; i++) if (sp_streq(g_dt.names[i], "method_missing")) g_dt.mm = i;
  g_dt.status = sp_xcalloc((size_t)g_dt.nnames + 1, 1);
  g_dt.ans = sp_xcalloc((size_t)g_dt.nnames + 1, sizeof *g_dt.ans);
  /* the names some definition of the program holds: a method's, an
     attribute's, an alias's; another name no class answers */
  for (int i = 0; i < g_dt.nnames; i++) anh_add(&g_dt.idx, g_dt.names[i]);
  unsigned char *def = sp_xcalloc((size_t)g_dt.nnames + 1, 1);   /* 1 defined, 2 by a class the table cannot hold */
#define DT_MARK(nm, ok) do { int _i = anh_find(&g_dt.idx, (nm)); if (_i >= 0) def[_i] = (unsigned char)(def[_i] == 2 || !(ok) ? 2 : 1); } while (0)
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name) continue;
    const char *mn = sc->shadow && sc->shadow_user ? sc->shadow_user : sc->name;
    int ok = sc->class_id >= 0 && dt_def_ok(c, sc->class_id, sc->is_cmethod ? 1 : 0);
    DT_MARK(sc->name, ok);
    if (mn != sc->name) DT_MARK(mn, ok);
  }
  for (int k = 0; k < ncls; k++) {
    ClassInfo *ki = &c->classes[k];
    int ok = dt_def_ok(c, k, 0), okc = dt_def_ok(c, k, 1);
    for (int i = 0; i < ki->nreaders; i++) DT_MARK(ki->readers[i], ok);
    for (int i = 0; i < ki->nwriters; i++) {
      char *wn = setter_name_of(ki->writers[i]);
      DT_MARK(wn, ok);
      free(wn);
    }
    for (int i = 0; i < ki->nsg_readers; i++) DT_MARK(ki->sg_readers[i], okc);
    for (int i = 0; i < ki->nsg_writers; i++) {
      char *wn = setter_name_of(ki->sg_writers[i]);
      DT_MARK(wn, okc);
      free(wn);
    }
    for (int i = 0; i < ki->naliases; i++) DT_MARK(ki->alias_new[i], ki->alias_sg && ki->alias_sg[i] ? okc : ok);
  }
#undef DT_MARK
  for (int i = 0; i < g_dt.nnames; i++) {
    const char *n = g_dt.names[i];
    /* (no send calls initialize: desugar_dynamic_send makes no arm of it) */
    if (sp_streq(n, "initialize") || sp_streq(n, "initialize_copy")) { g_dt.status[i] = DTS_EXCLUDED; continue; }
    /* (a name the compiler made, or a prepend's hidden copy, keeps the case a literal of it has) */
    int site = def[i] == 2 || (i != g_dt.mm && dsend_builtin_name(c, n)) ||
               name_is_synth_method(c, n) || comp_name_is_shadow_copy(c, n, SHADOW_PREP);
    if (!def[i] || site) {
      g_dt.status[i] = site ? DTS_SITE : DTS_TABLE;
      continue;
    }
    DtAns *as = sp_xcalloc((size_t)ncls * 2 + 1, sizeof *as);
    int varies = dt_name_varies(c, n);
    for (int k = 0; k < ncls; k++)
      for (int side = 0; side < 2; side++) {
        int ok = dt_class_ok(c, k, side);
        /* (a module has no instances: the classes that include it answer) */
        if (!ok && side == 0 && dt_def_ok(c, k, 0)) continue;
        /* (a class the table cannot hold only says whether it answers: any answer needs the site) */
        if (!ok) {
          if (!site && cplan_send_row(c, k, n, side, NULL)) site = 1;
          continue;
        }
        as[k * 2 + side] = dt_answer(c, k, n, side);
        if (as[k * 2 + side].kind == DT_SITE || (varies && !site && dt_row_moves(c, k, n, side, &as[k * 2 + side]))) site = 1;
      }
    g_dt.ans[i] = as;
    g_dt.status[i] = site ? DTS_SITE : DTS_TABLE;
  }
  /* a method_missing the table cannot call: the program keeps its cases */
  if (g_dt.mm >= 0 && g_dt.status[g_dt.mm] == DTS_SITE) c->dt_table_on = -1;
  free(def);
}

int dsend_table_ready(Compiler *c) {
  if (!dsend_table_on(c)) return 0;
  dt_build(c);
  return c->dt_table_on > 0;
}

int dsend_table_answers(Compiler *c, const char *name) {
  if (!dsend_table_ready(c) || !name) return 0;
  int i = anh_find(&g_dt.idx, name);
  if (i >= 0) return g_dt.status[i] != DTS_SITE;
  return 1;   /* (a name no send reaches: no class answers it, as the miss says) */
}

void dsend_table_note_use(Compiler *c) { (void)c; g_dt.used = 1; }
int dsend_table_has_mm(Compiler *c) { return dsend_table_ready(c) && g_dt.mm >= 0; }
int dsend_table_used(Compiler *c) { (void)c; return g_dt.used; }

typedef struct { int sym, i; } DtRowKey;
static int dt_rowkey_cmp(const void *a, const void *b) {
  const DtRowKey *x = a, *y = b;
  return (x->sym > y->sym) - (x->sym < y->sym);
}

/* The rows of class k's side: the names whose answer there differs from
   the superclass's, sorted by symbol. Their thunks and presence functions
   go to fns. How many rows. */
static int dt_emit_rows(Compiler *c, int k, int side, Buf *fns, Buf *rows) {
  DtRowKey *keys = sp_xmalloc(sizeof *keys * (size_t)(g_dt.nnames + 1));
  int nk = 0, p = dt_parent(c, k);
  DtAns none;
  memset(&none, 0, sizeof none);
  for (int i = 0; i < g_dt.nnames; i++) {
    if (!g_dt.ans[i] || g_dt.status[i] == DTS_EXCLUDED) continue;
    const DtAns *a = &g_dt.ans[i][k * 2 + side];
    const DtAns *pa = p >= 0 ? &g_dt.ans[i][p * 2 + side] : &none;
    if (dt_same(a, pa)) continue;
    keys[nk].sym = comp_sym_intern(c, g_dt.names[i]);
    keys[nk].i = i;
    nk++;
  }
  qsort(keys, (size_t)nk, sizeof *keys, dt_rowkey_cmp);
  for (int r = 0; r < nk; r++) {
    int i = keys[r].i;
    const DtAns *a = &g_dt.ans[i][k * 2 + side];
    int flags = 0;
    char fn[64] = "0", live[64] = "0";
    if (g_dt.status[i] == DTS_SITE || a->kind == DT_SITE) flags |= DT_F_NEEDS_SITE;
    else if (a->kind == DT_NONE) flags |= DT_F_UNDEF;
    else if (a->kind == DT_FN) snprintf(fn, sizeof fn, "%s", a->fn);
    else if (a->kind == DT_ATTR) {
      snprintf(fn, sizeof fn, "sp_dtab_a%d_%d", k, i);
      buf_printf(fns, "static sp_RbVal %s(sp_RbVal self, int argc, const sp_RbVal *argv, sp_Proc *blk, int kwpos) {\n"
                      "  (void)argc; (void)argv; (void)blk; (void)kwpos;\n", fn);
      size_t len = strlen(g_dt.names[i]) - a->w;
      char *ivar = sp_xmalloc(len + 2);
      ivar[0] = '@';
      memcpy(ivar + 1, g_dt.names[i], len);
      ivar[len + 1] = '\0';
      emit_attr_ivar_thunk_body(c, k, a->w, ivar, fns);
      free(ivar);
      flags |= DT_F_ARITY;
    }
    if (a->guarded && !(flags & DT_F_NEEDS_SITE)) {
      CplanCells cs;
      mtab_enter(c);   /* (the table's guarded row: no call's question) */
      int g = cplan_guarded_presence(c, k, g_dt.names[i], 0, &cs);
      mtab_leave(c);
      if (g) {
        snprintf(live, sizeof live, "sp_dtab_l%d_%d", k, i);
        buf_printf(fns, "static int %s(void) { return ", live);
        emit_guarded_presence(c, &cs, fns);
        buf_puts(fns, "; }\n");
        flags |= DT_F_GUARDED;
      }
    }
    buf_printf(rows, "  { %d, %d, %d, %d, %d, %s, %s },\n", keys[r].sym, a->vis ? a->vis : 1, flags,
               a->amin, a->amax, fn, live);
  }
  free(keys);
  return nk;
}

/* See codegen_internal.h. */
void emit_dsend_table(Compiler *c, Buf *b) {
  if (!g_dt.used) return;
  Buf fns = {0}, rows = {0}, cls = {0};
  int ncls = c->nclasses > 0 ? c->nclasses : 1;
  for (int side = 0; side < 2; side++) {
    buf_printf(&cls, "static const sp_DsendClass sp_dtab_%s[%d] = {\n", side ? "meta" : "inst", ncls);
    for (int k = 0; k < c->nclasses; k++) {
      int ok = dt_class_ok(c, k, side), n = 0;
      if (ok) {
        Buf r = {0};
        n = dt_emit_rows(c, k, side, &fns, &r);
        if (n) buf_printf(&rows, "static const sp_DsendRow sp_dtab_r%d_%d[] = {\n%s};\n", k, side, r.p);
        free(r.p);
      }
      if (n) buf_printf(&cls, "  { sp_dtab_r%d_%d, %d, %d },\n", k, side, n, dt_parent(c, k));
      else buf_printf(&cls, "  { 0, 0, %d },\n", ok ? dt_parent(c, k) : -1);
    }
    if (c->nclasses == 0) buf_puts(&cls, "  { 0, 0, -1 },\n");
    buf_puts(&cls, "};\n");
  }
  if (fns.p) buf_puts(b, fns.p);
  if (rows.p) buf_puts(b, rows.p);
  buf_puts(b, cls.p);
  /* the NoMethodError of a name no row answers, and of a private or a
     protected method public_send meets, in CRuby's words; a row a send's
     own case was to answer raises what that send raised for a name none of
     its cases takes (its case was dropped: the count no definition takes) */
  buf_puts(b, "static sp_RbVal sp_dtab_miss(sp_RbVal recv, sp_sym name, int why) {\n"
              "  const char *m = sp_sym_to_s(name);\n"
              "  if (why == SP_DSEND_MISS_UNDEFINED || why == SP_DSEND_MISS_SITE) return sp_raise_nomethod(sp_nomethod_msg(m, recv));\n"
              "  sp_exc_stage_recv(recv);\n"
              "  return sp_raise_nomethod(sp_sprintf(\"%s method '%s' called for %s\", why == SP_DSEND_MISS_PRIVATE ? \"private\" : \"protected\", m, sp_nomethod_recv_desc(recv)));\n"
              "}\n");
  buf_printf(b, "static const sp_DsendTable sp_dtab_root = { %d, sp_dtab_inst, sp_dtab_meta, (sp_sym)%d, sp_dtab_miss };\n",
             c->nclasses, g_dt.mm >= 0 ? comp_sym_intern(c, "method_missing") : -1);
  buf_puts(b, "static void sp_dtab_install(void) { sp_dsend_install(&sp_dtab_root); }\n");
  free(fns.p); free(rows.p); free(cls.p);
}
