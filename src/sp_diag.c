/* sp_diag.c -- Layer 1 refusal diagnostics, deferral predicates, and
   --file-prefix-map path mapping (extracted from codegen_util.c for #20000). */

#include "sp_diag.h"
#include "call_plan.h"
#include "sp_xalloc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- --file-prefix-map ---- */
typedef struct { char *old_p; char *new_p; } FilePrefixMap;
static FilePrefixMap *g_fpm = NULL;
static int g_fpm_n = 0;

int codegen_file_prefix_map(const char *spec) {
  const char *eq = spec ? strchr(spec, '=') : NULL;
  if (!eq || eq == spec) return 0;
  g_fpm = sp_xrealloc(g_fpm, sizeof(*g_fpm) * (size_t)(g_fpm_n + 1));
  g_fpm[g_fpm_n].old_p = sp_xstrdup(spec);
  g_fpm[g_fpm_n].old_p[eq - spec] = '\0';
  g_fpm[g_fpm_n].new_p = sp_xstrdup(eq + 1);
  g_fpm_n++;
  return 1;
}

int codegen_file_prefix_map_at(int i, const char **old_p, const char **new_p) {
  if (i < 0 || i >= g_fpm_n) return 0;
  *old_p = g_fpm[i].old_p;
  *new_p = g_fpm[i].new_p;
  return 1;
}

const char *codegen_out_path(const char *path, char *buf, size_t sz) {
  if (!path || !g_fpm_n) return path;
  for (int i = g_fpm_n - 1; i >= 0; i--) {
    size_t ol = strlen(g_fpm[i].old_p);
    if (strncmp(path, g_fpm[i].old_p, ol) != 0) continue;
    snprintf(buf, sz, "%s%s", g_fpm[i].new_p, path + ol);
    return buf;
  }
  return path;
}

/* ---- Refusal state & deferral predicates ---- */
CgUnsupState g_unsup = { .armed = 0 };
CgDiagList g_diag;

static void (*g_refuse_at_hook)(Compiler *, int) = NULL;
static void (*g_refuse_obs_hook)(const char *) = NULL;

void sp_diag_set_refuse_hooks(void (*on_at)(Compiler *, int), void (*on_obs)(const char *)) {
  g_refuse_at_hook = on_at;
  g_refuse_obs_hook = on_obs;
}

int defer_refusals(void) {
  static int v = -1;
  if (v < 0) v = g_opt_defer_refusals;
  return v;
}

static int hook_define_method(const Compiler *c, int node) {
  if (!c || !c->nt || node < 0 || node >= c->node_cap || nt_int(c->nt, node, "define_method_name", 0) != 1) return 0;
  if (nt_int(c->nt, node, "dm_hook", 0)) return 1;
  int sc = c->nscope[node];
  const char *nm = sc > 0 ? c->scopes[sc].name : NULL;
  return nm && c->scopes[sc].is_cmethod && (sp_streq(nm, "method_added") || sp_streq(nm, "singleton_method_added"));
}

int defer_refusals_at(const Compiler *c, int node) {
  if (defer_refusals() || hook_define_method(c, node)) return 1;
  if (!c || !c->nt || node < 0) return 0;
  return nt_int(c->nt, node, "hook_blk_copied", 0) || nt_file_defers(c->nt, (int)nt_int(c->nt, node, "node_file", -1));
}

int collect_emit_anyway(void) {
  static int v = -1;
  if (v < 0) v = getenv("SP_COLLECT_ERRORS") ? 1 : 0;
  return v;
}

int emit_types_on(void) {
  static int v = -1;
  if (v < 0) v = g_opt_emit_types != NULL;
  return v;
}

int refusals_go_on(void) { return collect_emit_anyway() || emit_types_on(); }

static int unsup_muted(const char *file, int line, const char *msg) {
  for (int i = g_unsup.mute_lo; i < g_unsup.mute_hi && i < g_diag.n; i++) {
    const SpDiag *d = &g_diag.items[i];
    if (d->line == line && !strcmp(d->msg, msg) && (!d->file == !file) && (!file || !strcmp(d->file, file))) return 1;
  }
  return 0;
}

static void diag_record(const char *file, int line, const char *msg) {
  SP_VEC_ENSURE(g_diag.items, g_diag.cap, g_diag.n + 1, 16);
  g_diag.items[g_diag.n].file = file ? sp_xstrdup(file) : NULL;
  g_diag.items[g_diag.n].line = line;
  g_diag.items[g_diag.n].msg = sp_xstrdup(msg);
  g_diag.n++;
}

void format_refusal_since(int first, char *msg, size_t cap) {
  if (g_diag.n <= first) { snprintf(msg, cap, "refused at compile time"); return; }
  const SpDiag *d = &g_diag.items[g_diag.n - 1];
  if (d->line > 0) snprintf(msg, cap, "%s:%d: %s", d->file ? d->file : "?", d->line, d->msg);
  else snprintf(msg, cap, "%s", d->msg);
}

void discard_refusals(int first, int end) {
  if (first == end) return;
  for (int i = first; i < end; i++) {
    free((char *)g_diag.items[i].file);
    free((char *)g_diag.items[i].msg);
  }
  if (end < g_diag.n)
    memmove(g_diag.items + first, g_diag.items + end, sizeof *g_diag.items * (size_t)(g_diag.n - end));
  g_diag.n -= end - first;
}

__attribute__((noreturn)) void unsup_leave(const char *file, int line, const char *msg) {
  diag_record(file, line, msg);
  if (g_unsup.quiet && collect_mode() && g_unsup.armed) {
    if (g_refuse_obs_hook) g_refuse_obs_hook(NULL);
    longjmp(g_unsup.recover, 1);
  }
  if (!unsup_muted(file, line, msg)) {
    if (g_refuse_obs_hook) g_refuse_obs_hook(msg);
    if (line > 0) fprintf(stderr, "spinel: %s:%d: %s\n", file, line, msg);
    else fprintf(stderr, "spinel: %s\n", msg);
  }
  else if (g_refuse_obs_hook) g_refuse_obs_hook(NULL);
  if (collect_mode() && g_unsup.armed) longjmp(g_unsup.recover, 1);
  exit(1);
}

const char *unsup_pos(Compiler *c, int id, int *line) {
  *line = (int)nt_int(c->nt, id, "node_line", 0);
  int fid = (int)nt_int(c->nt, id, "node_file", 0);
  const char *file = nt_file_path(c->nt, fid);
  if (!file || !*file) file = c->nt->source_file;
  if (!file || !*file) file = "source.rb";
  return file;
}

__attribute__((noreturn)) void unsupported_feature(Compiler *c, int id, const char *msg) {
  if (g_unsup.probe) longjmp(g_unsup.recover, 1);
  if (g_refuse_at_hook) g_refuse_at_hook(c, id);
  int ln; const char *file = unsup_pos(c, cplan_refused_at(c, id), &ln);
  unsup_leave(file, ln, msg);
}

void unsupported_feature_collect(Compiler *c, int id, const char *msg) {
  if (!refusals_go_on() || g_unsup.probe) unsupported_feature(c, id, msg);
  if (g_refuse_at_hook) g_refuse_at_hook(c, id);
  int ln; const char *file = unsup_pos(c, id, &ln);
  diag_record(file, ln, msg);
  if (g_refuse_obs_hook) g_refuse_obs_hook(msg);
  if (ln > 0) fprintf(stderr, "spinel: %s:%d: %s\n", file, ln, msg);
  else fprintf(stderr, "spinel: %s\n", msg);
}

void unsupported_feature_in_place(Compiler *c, int id, const char *msg) {
  if (g_refuse_at_hook) g_refuse_at_hook(c, id);
  int ln; const char *file = unsup_pos(c, id, &ln);
  diag_record(file, ln, msg);
  g_unsup.stmt_deferrals++;
  g_unsup.deferred_diags++;
  if (g_refuse_obs_hook) g_refuse_obs_hook(msg);
  if (ln > 0) fprintf(stderr, "spinel: %s:%d: %s\n", file, ln, msg);
  else fprintf(stderr, "spinel: %s\n", msg);
}

void warn_unrouted_call(Compiler *c, int id, const char *what) {
  if (g_unsup.probe || id < 0) return;
  if (id >= c->unrouted_warned_n) {
    int n = c->nt->count > id ? c->nt->count : id + 1;
    unsigned char *g = sp_xrealloc(c->unrouted_warned, (size_t)n);
    memset(g + c->unrouted_warned_n, 0, (size_t)(n - c->unrouted_warned_n));
    c->unrouted_warned = g;
    c->unrouted_warned_n = n;
  }
  if (c->unrouted_warned[id]) return;
  c->unrouted_warned[id] = 1;
  int ln; const char *file = unsup_pos(c, id, &ln);
  const Scope *sc = ln > 0 ? NULL : comp_scope_of(c, id);
  if (sc && sc->def_node >= 0) file = unsup_pos(c, sc->def_node, &ln);
  int len = ln > 0 ? snprintf(NULL, 0, "%s:%d: %s", file, ln, what) : (int)strlen(what);
  char *site = sp_xmalloc((size_t)len + 1);
  if (ln > 0) snprintf(site, (size_t)len + 1, "%s:%d: %s", file, ln, what);
  else memcpy(site, what, (size_t)len + 1);
  for (int i = 0; i < c->unrouted_nsites; i++)
    if (!strcmp(c->unrouted_sites[i], site)) { free(site); return; }
  char **g = sp_xrealloc(c->unrouted_sites, sizeof *g * (size_t)(c->unrouted_nsites + 1));
  c->unrouted_sites = g;
  c->unrouted_sites[c->unrouted_nsites++] = site;
  if (ln > 0) fprintf(stderr, "spinel: %s:%d: warning: %s is not supported (raises NotImplementedError when reached)\n", file, ln, what);
  else fprintf(stderr, "spinel: warning: %s is not supported (raises NotImplementedError when reached)\n", what);
}
