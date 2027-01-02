#include "analyze_internal.h"
#include "../lib/sp_sym_names.h"
#include "sp_strtab.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "holder.h"
#include "repr.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include "value_origin.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>   /* getcwd: an_file_in_package */

/* The per-compile StopIteration facts (loop_may_stop). */
typedef struct {
  const Compiler *c; int nscopes, count;
  char *raises;              /* per scope: 1 may raise, 0 not (built), -1 not asked */
  ANameHash names; int *head, *next;   /* method scopes by name */
  ANameHash alnames; int *alhead, *alnext, nal; const char **alold;   /* `alias new old`: the olds, by new name */
  int *reopen, nreopen;      /* the program's reopened builtin classes */
  signed char *loop_memo;    /* per node: a loop's answer, -1 until asked */
  char *capt;                /* per scope: keeps its block (a kept block of it yields) */
  int **tg; int *ntg, *ctg;  /* per scope, the method scopes its body may call */
  int all, queues, lazy, in_loop, probe;
} SiFacts;

/* Per-Compiler analysis-utility caches owned by Compiler.an_util and freed in
   analyze_util_caches_free(c). Consolidates file-static caches so multiple
   compiles in one process neither leak heap memory nor need pointer-reuse
   ABA guards. */
typedef struct AnUtilCaches {
  struct { int *head, *next, cap, nclasses; unsigned pgen; } encl;
  struct { ANameHash names; int cnt, open; unsigned ver; unsigned long edits; } al;
  struct { int *ids, n, cnt; unsigned ver; unsigned long edits; } ba;
  struct { ANameHash names; unsigned ver; int cnt; } lzw;
  struct { ANameHash memo; unsigned char *ans; unsigned ver; unsigned long edits; int cnt; } cwtv;
  struct { ANameHash memo; const LocalVar **ans; unsigned ver; unsigned long edits; int cnt, nconsts; } cvt;
  struct { int *ans, *recv, *dep, *ndep; unsigned *stamp; int cap; unsigned gen; unsigned long edits; ImemoDepPool pool; } yci;
  struct { unsigned gen; unsigned long edits; ImemoDepPool pool; } bpm;   /* the owners of bp_method's kept answers */
  struct {
    unsigned gen;
    int nscopes, nclasses, cap, n;
    char **names;
    signed char *ans;
    int *next, *head;
    SpStrSet defined_set, aliased_set;
    int sets_stale;
  } udm;
  struct {
    int *ans; unsigned *stamp; int cap;
    unsigned prov_gen;
    unsigned *pstamp, *pgen, *pser; int *plow;
    int *dep, *depn;
    unsigned gen;
    unsigned long edits;
    unsigned tables[3];
  } bpcc;
  struct { int *ids, n, nclasses; unsigned shape; } iofc;
  SiFacts si;
  struct { const NodeTable *nt; char *keep; int count, nclasses, busy; unsigned version; unsigned long edits; } nkr;
  /* cmethod_takes_self_cls memo */
  int8_t *cm_selfcls;
  int cm_selfcls_n;
  unsigned cm_selfcls_gen;
  /* builtin_display_any memo */
  int bi_disp_ncls, bi_disp_nsc, bi_disp_val;
} AnUtilCaches;

static AnUtilCaches *an_util_caches(Compiler *c) {
  if (!c->an_util) {
    AnUtilCaches *p = sp_xcalloc(1, sizeof *p);
    p->encl.nclasses = -1;
    p->al.cnt = -1;
    p->ba.cnt = -1;
    p->lzw.cnt = -1;
    p->cwtv.cnt = -1;
    p->cvt.cnt = -1; p->cvt.nconsts = -1;
    p->yci.gen = 1; p->yci.edits = (unsigned long)-1;
    p->bpm.gen = 1; p->bpm.edits = (unsigned long)-1;
    p->udm.nscopes = -1; p->udm.nclasses = -1; p->udm.sets_stale = 1;
    p->bpcc.gen = 1; p->bpcc.edits = (unsigned long)-1; p->bpcc.prov_gen = 1;
    p->iofc.nclasses = -1;
    p->si.nscopes = -1; p->si.count = -1;
    p->cm_selfcls_n = -1;
    p->bi_disp_ncls = -1; p->bi_disp_nsc = -1;
    c->an_util = p;
  }
  return c->an_util;
}

static void si_facts_free(SiFacts *f) {
  if (f->tg) for (int s = 0; s < f->nscopes; s++) free(f->tg[s]);
  free(f->tg); free(f->ntg); free(f->ctg); free(f->raises); free(f->head); free(f->next); free(f->reopen); free(f->loop_memo); free(f->capt);
  free(f->alhead); free(f->alnext); free(f->alold);
  anh_free(&f->names); anh_free(&f->alnames);
  memset(f, 0, sizeof *f);
  f->nscopes = -1; f->count = -1;
}

/* The builtin class/module/exception names: one table, Spinel's native
   classes (builtin_class_at, builtin_names.c), read here and by the load
   graph. */

/* Library classes are constants only after their require, as in CRuby. */
static const BuiltinClass *builtin_row(const char *n) {
  if (!n) return NULL;
  int i = builtin_core_class_slot(n);
  const BuiltinClass *r = i >= 0 ? builtin_class_at(i) : NULL;
  if (!r) return NULL;
  if ((r->flags & BC_SOCKET) && !sp_feature_required("socket")) return NULL;
  if ((r->flags & BC_OSTRUCT) && !sp_feature_required("ostruct")) return NULL;
  if ((r->flags & BC_MONITOR) && !sp_feature_enabled("monitor")) return NULL;
  return r;
}

static int builtin_gated_core_slot(const char *n) {
  if (!n) return -1;
  int i = builtin_core_class_slot(n);
  if (i < 0) return -1;
  const BuiltinClass *r = builtin_class_at(i);
  if (r && (r->flags & BC_SOCKET) && !sp_feature_required("socket")) return -1;
  if (r && (r->flags & BC_OSTRUCT) && !sp_feature_required("ostruct")) return -1;
  if (r && (r->flags & BC_MONITOR) && !sp_feature_enabled("monitor")) return -1;
  return i;
}

/* a Process::RLIMIT_* constant of some platform's CRuby; its value, or the
   NameError where this platform has none, comes from the run time */
static const char *const PROCESS_RLIMIT_NAMES[] = {
  "RLIMIT_AS", "RLIMIT_CORE", "RLIMIT_CPU", "RLIMIT_DATA", "RLIMIT_FSIZE",
  "RLIMIT_MEMLOCK", "RLIMIT_MSGQUEUE", "RLIMIT_NICE", "RLIMIT_NOFILE",
  "RLIMIT_NPROC", "RLIMIT_NPTS", "RLIMIT_RSS", "RLIMIT_RTPRIO", "RLIMIT_RTTIME",
  "RLIMIT_SBSIZE", "RLIMIT_SIGPENDING", "RLIMIT_STACK", NULL };
static const char *const PROCESS_CLOCK_NAMES[] = {
  "CLOCK_MONOTONIC_RAW", "CLOCK_MONOTONIC_RAW_APPROX",
  "CLOCK_UPTIME_RAW", "CLOCK_UPTIME_RAW_APPROX", NULL };
int process_rlimit_const(const char *n) {
  return n && str_in(n, PROCESS_RLIMIT_NAMES);
}
/* The i-th of the names process_rlimit_const and then process_clock_const
   take; NULL past the last */
const char *process_platform_const_at(int i) {
  int nr = (int)(sizeof PROCESS_RLIMIT_NAMES / sizeof *PROCESS_RLIMIT_NAMES) - 1;
  if (i < 0) return NULL;
  return i < nr ? PROCESS_RLIMIT_NAMES[i] : PROCESS_CLOCK_NAMES[i - nr < 4 ? i - nr : 4];
}
/* a Process::CLOCK_* constant of some platform's CRuby whose clock other
   platforms lack; its value, or the NameError, comes from the run time */
int process_clock_const(const char *n) {
  return n && str_in(n, PROCESS_CLOCK_NAMES);
}

int is_builtin_class_name(const char *n) {
  const BuiltinClass *r = builtin_row(n);
  return r && (r->flags & BC_CLASS);
}
int is_builtin_module_name(const char *n) {
  const BuiltinClass *r = builtin_row(n);
  return r && (r->flags & BC_MODULE);
}
/* Is N a top-level constant CRuby defines before the program runs: a
   builtin class, module or exception class of one segment (Struct,
   StandardError, Thread, Process, Encoding), or the Errno module that
   holds the Errno::E* classes? A socket name counts once "socket" is
   required (builtin_row), SocketError too. */
static int builtin_const_name(const char *n);
int is_builtin_toplevel_const(const char *n) {
  if (!n || strstr(n, "::")) return 0;
  if (sp_streq(n, "SocketError") && !sp_feature_required("socket")) return 0;
  return builtin_const_name(n);
}
/* A library class may have a method table but no runtime class id.
   Reflect on its name without turning the lookup into a direct read. */
static int reflection_root_const(const char *n) {
  return is_builtin_toplevel_const(n) || is_loaded_stdlib_class(n);
}
/* Does `R.const_defined?(N)` see N from every class or module, as a
   top-level constant: one the program writes at the top level, a
   well-known one or a builtin's (is_builtin_toplevel_const)? */
int const_defined_top_level(Compiler *c, const char *n) {
  return const_name_resolves_top_level(c, n) || reflection_root_const(n);
}
/* The i-th builtin MODULE (Comparable, Enumerable, Kernel, Math, Signal,
   GC, ObjectSpace, Process): its name and runtime class id, 0 for one that
   is a class value by name only. Answers 0 past the last. */
int builtin_module_at(int i, const char **name, int *id) {
  const BuiltinClass *r;
  for (int k = 0; (r = builtin_class_at(k)) != NULL; k++) {
    if (!(r->flags & BC_MODULE)) continue;
    if (i-- > 0) continue;
    *name = r->name; *id = r->id;
    return 1;
  }
  return 0;
}
int is_builtin_exception_name(const char *n) {
  const BuiltinClass *r = builtin_row(n);
  if (r && (r->flags & BC_EXCEPTION)) return 1;
  /* the Errno:: family: the runtime picks a name from errno, out of CRuby's
     Errno names (lib/sp_errno_names.h), each an exception class */
  return n && strncmp(n, "Errno::", 7) == 0 && errno_const_listed(n + 7);
}
/* The pairs (class or module name, constant name) the program writes a
   constant under, for the tree as it is (program_writes_const_in): one
   walk of the class bodies, the path writes and the nils a desugaring
   dropped. Each question walked all of them, once for each pair, and N
   scoped reads of N names asked N pairs. */
struct ConstPairs { const NodeTable *nt; unsigned ver; unsigned long edits; int count; ANameHash keys, heads; };
static void const_pairs_clear(struct ConstPairs *p) {
  for (int i = 0; i < p->keys.n; i++) free((char *)p->keys.key[i]);
  for (int i = 0; i < p->heads.n; i++) free((char *)p->heads.key[i]);
  anh_free(&p->keys);
  anh_free(&p->heads);
  memset(&p->keys, 0, sizeof p->keys);
  memset(&p->heads, 0, sizeof p->heads);
}
void const_pairs_free(Compiler *c) {
  if (!c->const_pairs) return;
  const_pairs_clear(c->const_pairs);
  free(c->const_pairs);
  c->const_pairs = NULL;
}
/* The pair's key, "pn\001nm": in kb when it fits in kn bytes, else
   malloc'd */
static char *const_pair_key(char *kb, size_t kn, const char *pn, const char *nm) {
  size_t pl = strlen(pn), nl = strlen(nm);
  char *key = pl + nl + 2 <= kn ? kb : sp_xmalloc(pl + nl + 2);
  if (!key) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  memcpy(key, pn, pl); key[pl] = '\001'; memcpy(key + pl + 1, nm, nl + 1);
  return key;
}
static void const_pair_add(ANameHash *out, const char *pn, const char *nm) {
  if (!pn || !nm) return;
  char *key = const_pair_key(NULL, 0, pn, nm);
  if (anh_has(out, key)) free(key);
  else anh_add(out, key);
}
/* The constants subtree n (not entering a nested class, module or method)
   writes, as pn's */
static void body_const_writes(const Compiler *c, const NodeTable *nt, int n, const char *pn, ANameHash *out) {
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_scope_owner_kind(k)) return;
  /* (a multiple assignment's target too: `P, Q = ...`) */
  if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode ||
      k == NK_ConstantOperatorWriteNode || k == NK_ConstantTargetNode)
    const_pair_add(out, pn, key_name(c, n));
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) body_const_writes(c, nt, _ch, pn, out); }
}
/* the path `pn::nm` (or `::pn::nm`) that node is; none for `self::nm` */
static void path_const_write(const Compiler *c, const NodeTable *nt, int node, ANameHash *out) {
  if (node < 0) return;
  int par = nt_ref(nt, node, "parent");
  const_pair_add(out, par >= 0 ? key_name(c, par) : NULL, key_name(c, node));
}
static const ANameHash *const_pairs_of(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (!c->const_pairs) c->const_pairs = sp_xcalloc(1, sizeof *c->const_pairs);
  struct ConstPairs *p = c->const_pairs;
  if (p->nt == nt && p->ver == nt->version && p->edits == nt->edits && p->count == nt->count) return &p->keys;
  const_pairs_clear(p);
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++)
    NT_FOREACH_KIND(nt, dk[dh], d) {
      const char *dn = class_def_opens_cref(nt, d) ? class_def_key(c, d) : NULL;
      if (dn) body_const_writes(c, nt, class_def_body(nt, d), dn, &p->keys);
      /* heads: the path P::N of a header such as `class Encoding::Converter` */
      int cp = class_def_path(nt, d), q = cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode ? nt_ref(nt, cp, "parent") : -1;
      if (q >= 0 && nt_kind(nt, q) == NK_ConstantReadNode) const_pair_add(&p->heads, nt_str(nt, q, "name"), nt_str(nt, cp, "name"));
    }
  static const NodeKind writes[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                     NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (int i = 0; i < 4; i++)
    NT_FOREACH_KIND(nt, writes[i], w) path_const_write(c, nt, nt_ref(nt, w, "target"), &p->keys);
  NT_FOREACH_KIND(nt, NK_ConstantPathTargetNode, t) path_const_write(c, nt, t, &p->keys);
  /* a self-alias write the desugaring dropped (desugar_constant_path_self_alias) */
  for (int i = 0; i < nt->ndropped_targets; i++) path_const_write(c, nt, nt->dropped_targets[i], &p->keys);
  p->nt = nt; p->ver = nt->version; p->edits = nt->edits; p->count = nt->count;
  return &p->keys;
}
/* Does a write give the constant nm a value: `nm = v` in any form, or a
   const_set that may name it? */
static int const_name_takes_value(Compiler *c, const char *nm) {
  static const NodeKind writes[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
                                     NK_ConstantOperatorWriteNode, NK_ConstantTargetNode, NK_ConstantPathTargetNode };
  static const NodeKind paths[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                    NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  const NodeTable *nt = c->nt;
  for (size_t w = 0; w < sizeof writes / sizeof writes[0]; w++)
    NT_FOREACH_KIND(nt, writes[w], i) if (sp_streq(nt_str(nt, i, "name"), nm)) return 1;
  for (size_t w = 0; w < sizeof paths / sizeof paths[0]; w++)
    NT_FOREACH_KIND(nt, paths[w], i) {
      int t = nt_ref(nt, i, "target");
      if (t >= 0 && sp_streq(nt_str(nt, t, "name"), nm)) return 1;
    }
  NT_FOREACH_KIND(nt, NK_CallNode, i) {
    if (!sp_streq(nt_str(nt, i, "name"), "const_set")) continue;
    int argc = 0;
    const int *argv = nt_call_args(nt, i, &argc);
    const char *set = argc > 0 ? an_literal_name(nt, argv[0]) : NULL;
    if (!set || sp_streq(set, nm)) return 1;
  }
  return 0;
}

static int node_in_openssl_package(const NodeTable *nt, int node) {
  int fid = (int)nt_int(nt, node, "node_file", -1);
  if (nt_file_tier(nt, fid) != SP_LIB_PACKAGE) return 0;
  const char *path = nt_file_path(nt, fid);
  size_t n = path ? strlen(path) : 0;
  return n >= 19 && sp_streq(path + n - 19, "/openssl/openssl.rb");
}

/* May the program make an OpenSSL::SSL::SSLServer? Outside the package it
   has to name the class, or its own code (or a -I root's) reads a constant
   by a computed name; no bundled library reads this one so. */
static int program_may_name_ssl_server(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    const char *s = NULL;
    if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) s = nt_str(nt, i, "name");
    /* (a literal the program wrote: the compiler adds class names of its own,
       with no file) */
    else if (k == NK_SymbolNode && nt_int(nt, i, "node_file", -1) >= 0) s = nt_str(nt, i, "value");
    else if (k == NK_StringNode && nt_int(nt, i, "node_file", -1) >= 0) s = nt_str(nt, i, "content");
    else if (k == NK_CallNode && sp_streq(nt_str(nt, i, "name"), "const_get")) {
      int argc = 0;
      const int *argv = nt_call_args(nt, i, &argc);
      int tier = nt_file_tier(nt, (int)nt_int(nt, i, "node_file", -1));
      if (argc > 0 && !an_literal_name(nt, argv[0]) && (tier == SP_LIB_NONE || tier == SP_LIB_ROOT)) return 1;
    }
    /* (`send(:const_get, name)` too) */
    if (s && (strstr(s, "SSLServer") || (k == NK_SymbolNode && sp_streq(s, "const_get"))) &&
        !node_in_openssl_package(nt, i)) return 1;
  }
  return 0;
}

/* Can call `call` be Addrinfo#bind (0 args) or Addrinfo#listen (0 or 1 arg)?
   A call on a constant that only ever names a class or module, or one with
   more fixed arguments than Addrinfo takes (such as
   `TLS.listen(server, host, port, ctx)` or `method.bind(obj)`), cannot be an
   Addrinfo socket maker. A method that holds the call may run by a name the
   compiler does not see, so no call is left out as unreached. */
static int call_may_be_addrinfo_maker(Compiler *c, int call, const char *nm) {
  int max_args = sp_streq(nm, "bind") ? 0 : sp_streq(nm, "listen") ? 1 : -1;
  if (max_args < 0) return 0;
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, call, "receiver");
  if (r < 0) return 0;
  if (nt_is_const_ref_kind(nt_kind(nt, r)) && const_node_class_ref(c, r) != CLASS_REF_NONE &&
      !const_name_takes_value(c, nt_str(nt, r, "name")))
    return 0;
  /* OpenSSL::SSL::SSLServer#listen hands on to the server it was made with */
  if (node_in_openssl_package(nt, call) && !program_may_name_ssl_server(c))
    return 0;
  int argc = 0;
  const int *argv = nt_call_args(nt, call, &argc);
  int fixed = 0;
  for (int a = 0; a < argc; a++) {
    NodeKind ak = nt_kind(nt, argv[a]);
    if (ak == NK_SplatNode) continue;
    if (ak == NK_KeywordHashNode) {
      int n = 0;
      const int *el = nt_arr(nt, argv[a], "elements", &n);
      int has_fixed_kw = 0;
      for (int e = 0; e < n; e++) {
        if (nt_kind(nt, el[e]) != NK_AssocSplatNode) { has_fixed_kw = 1; break; }
      }
      if (!has_fixed_kw) continue;
    }
    fixed++;
  }
  return fixed <= max_args;
}

/* Does the program make a handle of class Socket? A call on the constant
   Socket (or ::Socket) that answers one: new, pair, socketpair, for_fd,
   tcp, unix and the server-socket makers; or, in a program that names
   Addrinfo or asks a socket for an address, a call of listen or bind
   that can reach Addrinfo#listen or Addrinfo#bind and answer a Socket.
   Asked once, of the program as written: the analysis and the emission
   must agree on it, and the nodes made later (a dispatch's speculative
   `K.new` arm per class, Socket among them) are not calls the program makes. */
int program_makes_socket_class(Compiler *c) {
  if (c->sock_cls_ver) return c->sock_cls;
  c->sock_cls_ver = 1;
  c->sock_cls = 0;
  static const char *const makers[] = { "new", "pair", "socketpair", "for_fd", "tcp", "unix",
                                        "tcp_server_sockets", "udp_server_sockets",
                                        "unix_server_socket", NULL };
  const NodeTable *nt = c->nt;
  int address = 0, listens = 0;
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, i) if (sp_streq(nt_str(nt, i, "name"), "Addrinfo")) { address = 1; break; }
  if (!address) NT_FOREACH_KIND(nt, NK_ConstantPathNode, i) if (sp_streq(nt_str(nt, i, "name"), "Addrinfo")) { address = 1; break; }
  NT_FOREACH_KIND(nt, NK_CallNode, i) {
    const char *nm = nt_str(nt, i, "name");
    int k = 0;
    if (!listens && nm && call_may_be_addrinfo_maker(c, i, nm)) listens = 1;
    if (nm && (sp_streq(nm, "local_address") || sp_streq(nm, "remote_address") || sp_streq(nm, "connect_address"))) address = 1;
    while (nm && makers[k] && strcmp(nm, makers[k]) != 0) k++;
    if (!nm || !makers[k]) continue;
    int r = nt_ref(nt, i, "receiver");
    if (r < 0) continue;
    NodeKind rk = nt_kind(nt, r);
    if (rk != NK_ConstantReadNode && !(rk == NK_ConstantPathNode && nt_ref(nt, r, "parent") < 0))
      continue;
    const char *cn = nt_str(nt, r, "name");
    if (cn && strcmp(cn, "Socket") == 0) { c->sock_cls = 1; break; }
  }
  if (address && listens) c->sock_cls = 1;
  return c->sock_cls;
}
/* Does the program write the constant nm into the class or module named pn:
   in a body of it, or through the path `pn::nm = v`? */
int program_writes_const_in(Compiler *c, const char *pn, const char *nm) {
  if (!pn || !nm) return 0;
  char kb[256], *key = const_pair_key(kb, sizeof kb, pn, nm);
  int r = anh_has(const_pairs_of(c), key);
  if (key != kb) free(key);
  return r;
}
/* May the read of k::nm through the key of the leaf reach a constant of k's
   own table? Yes when some write of the leaf puts it on k's table, or no
   write of the leaf is a node at all; a leaf written only on singleton
   tables (`class << self; nm = v`) is no constant of k. */
int const_leaf_on_class_table(Compiler *c, int k, const char *nm) {
  int any = 0;
  NT_FOREACH_KIND(c->nt, NK_ConstantWriteNode, w) {
    const char *wn = nt_str(c->nt, w, "name");
    if (!wn || strcmp(wn, nm) != 0) continue;
    any = 1;
    if (!elab_const_write_on_singleton(c, w) && elab_const_write_owner(c, w) == k) return 1;
  }
  return !any;
}
/* Does a class or module header open the path `pn::nm` (`class
   Encoding::Converter`)? */
static int program_opens_path(Compiler *c, const char *pn, const char *nm) {
  if (!pn || !nm) return 0;
  const_pairs_of(c);
  char kb[256], *key = const_pair_key(kb, sizeof kb, pn, nm);
  int r = anh_has(&c->const_pairs->heads, key);
  if (key != kb) free(key);
  return r;
}
/* Does the program write the constant nm through a path whose parent names
   class or module k by another name (`Alias::NAME = v`, with `Alias = K`)?
   (The parent's class is asked of the node, which may ask this again of an
   outer path: not inside that question.) */
static int program_writes_const_through(Compiler *c, int k, const char *nm) {
  static int asking;
  if (asking) return 0;
  const NodeTable *nt = c->nt;
  static const NodeKind writes[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                     NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  int hit = 0;
  asking = 1;
  for (int i = 0; i < 5 && !hit; i++)
    NT_FOREACH_KIND(nt, i < 4 ? writes[i] : NK_ConstantPathTargetNode, w) {
      int t = i < 4 ? nt_ref(nt, w, "target") : w;
      if (t < 0 || !sp_streq(nt_str(nt, t, "name"), nm)) continue;
      int par = nt_ref(nt, t, "parent");
      NodeKind pk = par >= 0 ? nt_kind(nt, par) : NK_NONE;
      if ((nt_is_const_ref_kind(pk)) && const_node_class_index(c, par) == k) { hit = 1; break; }
    }
  asking = 0;
  return hit;
}
/* Does the program write the constant nm through a path whose parent
   names the builtin in core slot `core` as the record resolves it there
   (`File::NAME = v`, File not reopened)? */
static int program_writes_core_const(Compiler *c, int core, const char *nm) {
  const NodeTable *nt = c->nt;
  static const NodeKind writes[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                     NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (int i = 0; i < 5; i++)
    NT_FOREACH_KIND(nt, i < 4 ? writes[i] : NK_ConstantPathTargetNode, w) {
      int t = i < 4 ? nt_ref(nt, w, "target") : w;
      if (t < 0 || !sp_streq(nt_str(nt, t, "name"), nm)) continue;
      int par = nt_ref(nt, t, "parent"), wc = -1;
      if (par >= 0 && elab_class_ref_at(c, par, &wc) < 0 && wc == core) return 1;
    }
  return 0;
}
/* The Ruby leaf of a class's name: a name elab_prov_apply gave
   (`Cache__Coder`) carries its path, and its leaf is the last component. */
static const char *class_leaf_name(const char *n) {
  const char *l = n;
  for (const char *p = n; (p = strstr(p, "__")) != NULL; p += 2) l = p + 2;
  return l;
}
/* May NAME be a constant of program class or module k, by its own
   definitions or its ancestors' (a superclass, an included or prepended
   module)? A class
   or module the program nests in k, a constant it writes in a body of k or
   through `k::NAME = v`, or one a write the analysis cannot place may
   define (a path written through a dynamic parent, const_set). *sub is the
   class or module the member is, -1 when it is a value or unknown. `seen`
   holds, per class, one more than the least depth the search entered it at
   (0: not yet): a class met again no nearer is not searched again, since
   modules that each include several of the ones before them are reached by
   a number of routes that grows with every link. */
static int g_cmhc_sure;   /* (class_sure_has_const: the mixins that may not run are not walked) */
static int class_may_have_const_from(Compiler *c, int k, const char *nm, int *sub, int depth, int *seen) {
  if (k < 0 || k >= c->nclasses || depth > 32) return 0;
  if (seen[k] && seen[k] <= depth + 1) return 0;
  seen[k] = depth + 1;
  ClassInfo *ki = &c->classes[k];
  if (!ki->name) return 1;
  for (int j = 0; j < c->nclasses; j++)
    if (c->classes[j].enclosing_class == k && c->classes[j].name &&
        (sp_streq(class_leaf_name(c->classes[j].name), nm) || sp_streq(c->classes[j].name, nm))) {
      *sub = j;
      return 1;
    }
  /* a class declared under a qualified name (native_struct "M::Leaf") is
     keyed by its leaf, with no enclosing link to check */
  size_t nl = strlen(nm);
  for (int j = 0; j < c->nclasses; j++) {
    const char *rn = c->classes[j].enclosing_class < 0 ? c->classes[j].ruby_name_cache : NULL;
    size_t rl = rn ? strlen(rn) : 0;
    if (rl > nl + 2 && sp_streq(rn + rl - nl, nm) && !strncmp(rn + rl - nl - 2, "::", 2)) { *sub = j; return 1; }
  }
  const char *kl = class_leaf_name(ki->name);
  if (program_writes_const_in(c, ki->name, nm) || (kl != ki->name && program_writes_const_in(c, kl, nm)) ||
      program_writes_const_through(c, k, nm)) {
    *sub = comp_class_at_ruby_path(c, nm);
    return 1;
  }
  if (class_may_have_const_from(c, ki->parent, nm, sub, depth + 1, seen)) return 1;
  for (int i = 0; i < ki->nincluded_mods; i++)
    if (class_may_have_const_from(c, ki->included_mods[i], nm, sub, depth + 1, seen)) return 1;
  for (int i = 0; i < ki->nprepended_mods; i++)
    if (class_may_have_const_from(c, ki->prepended_mods[i], nm, sub, depth + 1, seen)) return 1;
  /* an include or a prepend the record holds that may not run (under a
     condition the run decides) brings the module's constants when it does */
  if (!g_cmhc_sure) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, k, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
      int m = elab_mixin_module(c, &mx[i]);
      if (m >= 0 && m < c->nclasses && class_may_have_const_from(c, m, nm, sub, depth + 1, seen)) return 1;
    }
  }
  /* a class's chain ends at Object, whose modules (a top-level include,
     Kernel) a scoped read reaches, though not Object's own constants: not a
     module's, nor a class's below BasicObject (`K::C`, with C in a module
     the top level includes) */
  if (depth == 0 && !comp_class_is_module(c, ki) && !class_is_blank_slate(c, k)) {
    const int roots[] = { comp_core_class(c, CORE_OBJECT), comp_core_class(c, CORE_KERNEL) };
    for (int r = 0; r < 2; r++) {
      int o = roots[r];
      if (r == 0 && o < 0) {
        for (int i = 0; i < c->ntoplevel_includes; i++)
          if (class_may_have_const_from(c, c->toplevel_includes[i], nm, sub, depth + 1, seen)) return 1;
        continue;
      }
      if (o < 0 || o == k) continue;
      ClassInfo *oi = &c->classes[o];
      if (r == 1 && class_may_have_const_from(c, o, nm, sub, depth + 1, seen)) return 1;
      for (int i = 0; r == 0 && i < oi->nincluded_mods; i++)
        if (class_may_have_const_from(c, oi->included_mods[i], nm, sub, depth + 1, seen)) return 1;
      for (int i = 0; r == 0 && i < c->ntoplevel_includes; i++)
        if (class_may_have_const_from(c, c->toplevel_includes[i], nm, sub, depth + 1, seen)) return 1;
      for (int i = 0; r == 0 && i < oi->nprepended_mods; i++)
        if (class_may_have_const_from(c, oi->prepended_mods[i], nm, sub, depth + 1, seen)) return 1;
    }
  }
  return 0;
}
static int class_may_have_const(Compiler *c, int k, const char *nm, int *sub, int depth) {
  int *seen = calloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), sizeof *seen);
  if (!seen) return 1;   /* unknown: it may */
  int r = class_may_have_const_from(c, k, nm, sub, depth, seen);
  free(seen);
  return r;
}
/* Can the program define constant `nm` where no class body or `P::NAME = v`
   path shows it: through a path whose parent is not a constant
   (`self::NAME = v`, `klass::NAME = v`), which places the name it writes?
   A const_set places none: with a literal name it re-assigns a constant
   the program already defines, a C global, and with a computed one it is
   refused (or raises, deferred), so neither makes NAME a member of P. A
   send dispatch's const_set arm (`target.send(m, *args)`, desugared over
   every candidate name) is one with a computed name. */
typedef struct { int any; int n, cap; const char **names; } DynConsts;
static void dyn_consts_add(DynConsts *d, const char *nm) {
  if (!nm) { d->any = 1; return; }
  SP_VEC_ENSURE(d->names, d->cap, d->n + 1, 16);
  d->names[d->n++] = nm;
}
static void places_consts_dynamically(Compiler *c, DynConsts *d) {
  const NodeTable *nt = c->nt;
  static const NodeKind writes[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                     NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (int i = 0; i < 4; i++)
    NT_FOREACH_KIND(nt, writes[i], w) {
      int t = nt_ref(nt, w, "target"), q = t >= 0 ? nt_ref(nt, t, "parent") : -1;
      if (q >= 0 && !nt_is_const_ref_kind(nt_kind(nt, q)))
        dyn_consts_add(d, nt_str(nt, t, "name"));
    }
  NT_FOREACH_KIND(nt, NK_ConstantPathTargetNode, t) {
    int q = nt_ref(nt, t, "parent");
    if (q >= 0 && !nt_is_const_ref_kind(nt_kind(nt, q)))
      dyn_consts_add(d, nt_str(nt, t, "name"));
  }
}
static int program_places_const_dynamically(Compiler *c, const char *nm) {
  /* a walk over the program, asked once per defined? path: once per tree */
  static long long memo_ver = -1; static DynConsts memo;
  if (c->nt->version != memo_ver) {
    free(memo.names);
    memset(&memo, 0, sizeof memo);
    places_consts_dynamically(c, &memo);
    memo_ver = c->nt->version;
  }
  if (memo.any) return 1;
  for (int i = 0; i < memo.n; i++) if (sp_streq(memo.names[i], nm)) return 1;
  return 0;
}
int const_seg_builtin(Compiler *c, int id);
static int builtin_scope_lacks_member(Compiler *c, int seg);
/* The scope a constant path segment names, for defined?: a class or module
   of the program (its index), or -1 for one whose constants are not the
   program's to list (a builtin, the top level, a value, a dynamic parent).
   *missing is set when a segment is provably no member of its parent. */
static int const_path_scope(Compiler *c, int seg, int *missing) {
  const NodeTable *nt = c->nt;
  NodeKind sk = nt_kind(nt, seg);
  const char *nm = key_name(c, seg);
  if (!nm) return -1;
  if (sk == NK_ConstantReadNode) {
    int k = const_node_class_index(c, seg);
    return k >= 0 && !c->classes[k].is_builtin_const && !comp_const(c, nm) ? k : -1;
  }
  if (sk != NK_ConstantPathNode) return -1;
  int par = nt_ref(nt, seg, "parent");
  int pk;
  if (par < 0) {                                  /* `::NAME`: the top level */
    int k = const_node_class_index(c, seg);
    return k >= 0 && c->classes[k].enclosing_class < 0 && !c->classes[k].is_builtin_const &&
           !comp_const(c, nm) ? k : -1;
  }
  NodeKind pkk = nt_kind(nt, par);
  if (!nt_is_const_ref_kind(pkk)) return -1;
  pk = const_path_scope(c, par, missing);
  if (*missing || pk < 0) {
    /* a builtin scope holds only its own members (String::Foo, with Foo
       defined at the top level, names nothing) */
    if (!*missing && builtin_scope_lacks_member(c, seg)) { *missing = 1; return -1; }
    /* a builtin, the top level, a value: ask the record or the written path */
    int k = elab_class_ref_at(c, seg, NULL);
    if (k < 0) k = comp_node_explicit_class(c, seg);
    if (k < 0) {
      char path[512] = "";
      const_path_written(nt, seg, path, sizeof path);
      if (path[0]) k = comp_class_at_ruby_path(c, path);
    }
    if (k < 0) k = comp_class_at_ruby_path(c, nm);
    return !*missing && k >= 0 && !c->classes[k].is_builtin_const && !comp_const(c, nm) ? k : -1;
  }
  int sub = -1;
  if (class_may_have_const(c, pk, nm, &sub, 0)) return sub >= 0 && !c->classes[sub].is_builtin_const ? sub : -1;
  if (program_places_const_dynamically(c, nm)) return -1;
  /* a member the runtime gives a program module: a builtin exception
     (JSON::ParserError) or an FFI constant */
  const char *pn = nt_str(nt, par, "name");
  if (const_seg_builtin(c, seg)) return -1;
  for (int i = 0; pn && i < c->n_ffi_consts; i++)
    if (sp_streq(c->ffi_consts[i].mod, pn) && sp_streq(c->ffi_consts[i].name, nm)) return -1;
  *missing = 1;
  return -1;
}
/* The module among the includes and prepends of program class or module
   k that may not run whose constants hold nm, where k's ancestry as it
   stands for sure holds no such constant: the one whose run decides
   whether `K::NM` finds it. -1 for none, or for more than one. */
static int class_const_by_may_mixin_at(Compiler *c, int k, const char *nm, int depth) {
  if (k < 0 || k >= c->nclasses || !nm || c->classes[k].is_builtin_const || c->classes[k].is_native_class) return -1;
  int sub = -1;
  g_cmhc_sure = 1;
  int sure = class_may_have_const(c, k, nm, &sub, 0);
  g_cmhc_sure = 0;
  if (sure) return -1;
  int nmx = 0, mod = -1;
  const LrMixin *mx = elab_class_mixins(c, k, &nmx);
  for (int i = 0; i < nmx; i++) {
    if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
    int m = elab_mixin_module(c, &mx[i]);
    if (m < 0 || m >= c->nclasses || m == mod || !class_may_have_const(c, m, nm, &sub, 1)) continue;
    if (mod >= 0) return -1;
    mod = m;
  }
  /* (a module that holds the name only through its own include that may not run: that include's module decides) */
  if (mod >= 0 && depth < 8) {
    g_cmhc_sure = 1;
    int msure = class_may_have_const(c, mod, nm, &sub, 1);
    g_cmhc_sure = 0;
    if (!msure) return class_const_by_may_mixin_at(c, mod, nm, depth + 1);
  }
  return mod;
}
int class_const_by_may_mixin(Compiler *c, int k, const char *nm) {
  return class_const_by_may_mixin_at(c, k, nm, 0);
}
/* Does module m hold constant nm in its own ancestry as it stands for sure? */
static int module_sure_has_const(Compiler *c, int m, const char *nm) {
  int sub = -1;
  g_cmhc_sure = 1;
  int r = class_may_have_const(c, m, nm, &sub, 1);
  g_cmhc_sure = 0;
  return r;
}
/* See compiler.h. */
int class_const_by_may_mixin_ahead(Compiler *c, int k, const char *nm, const char **mkey, int *fallback) {
  *mkey = NULL;
  if (k < 0 || k >= c->nclasses || !nm || strstr(nm, "::") || c->classes[k].is_builtin_const || c->classes[k].is_native_class)
    return -1;
  int mod = -1, sub = -1;
  const char *key = NULL;
  for (int j = k, n = 0; j >= 0 && j < c->nclasses && n < 64; j = c->classes[j].parent, n++) {
    const ClassInfo *ji = &c->classes[j];
    int sure = const_owned_by_class(c, j, nm);
    for (int i = 0; !sure && i < ji->nincluded_mods; i++) sure = module_sure_has_const(c, ji->included_mods[i], nm);
    for (int i = 0; !sure && i < ji->nprepended_mods; i++) sure = module_sure_has_const(c, ji->prepended_mods[i], nm);
    int nmx = 0, here = 0;
    const LrMixin *mx = ji->is_builtin_const || ji->is_native_class ? NULL : elab_class_mixins(c, j, &nmx);
    for (int i = 0; i < nmx; i++) {
      if ((mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) || !(elab_mixin_may_not_run(&mx[i]) || elab_mixin_may(c, &mx[i])))
        continue;
      int m = elab_mixin_module(c, &mx[i]);
      if (m < 0 || m >= c->nclasses || m == mod || !class_may_have_const(c, m, nm, &sub, 1)) continue;
      int mc = -1;
      const char *mk = const_get_resolve(c, m, nm, &mc);
      /* (two such modules, a class the module nests, or one beside a constant of j's own: the order is not this
         rule's to tell) */
      if (mod >= 0 || !mk || mc >= 0) return -1;
      mod = m; key = mk; here = 1;
    }
    if (sure) {
      if (here || mod < 0) return -1;
      *fallback = j;
      *mkey = key;
      return mod;
    }
  }
  return -1;
}
/* See compiler.h. */
int class_lacks_const(Compiler *c, int k, const char *nm) {
  int sub = -1;
  if (k < 0 || k >= c->nclasses || !nm || c->classes[k].is_builtin_const) return 0;
  return !class_may_have_const(c, k, nm, &sub, 0) && !program_places_const_dynamically(c, nm);
}
/* `P::...::NAME` where some segment names a class or module of the program
   that holds no such constant: the path names nothing, though each segment
   resolves by its own name (JSON::Coder, with only Cache::Coder defined). */
int const_path_misses_member(Compiler *c, int id) {
  if (nt_kind(c->nt, id) != NK_ConstantPathNode) return 0;
  int missing = 0;
  const_path_scope(c, id, &missing);
  return missing;
}
/* Does the read of path `id` reach the constant the leaf-keyed table holds
   under its leaf's name? Not through a builtin scope that holds no such
   member, not to a top-level constant from another scope, and not through
   a scope of the program that holds no such constant (`Holder::Top2`, with
   `Top2 = Top` in M only): CRuby's NameError, as a class's name there is.
   (const_path_misses_member asks the path's segments' types back through
   the inference of a builtin's constant, which asks this: once at a time.) */
int const_path_reaches_leaf_const(Compiler *c, int id) {
  if (nt_kind(c->nt, id) != NK_ConstantPathNode) return 1;
  if (const_path_in_closed_builtin(c, id) || const_path_misses_toplevel(c, id) || const_path_is_private(c, id)) return 0;
  /* a read the record bound to one member's slot is that member's, though
     its scope be one only the run makes (a C extension's module) */
  if (const_leaf_bound(c, id)) return 1;
  /* (nor where the record settles that the scope the path names, a class
     or module of the program, holds no such constant: Outer::TOPV read in
     Item, whose own Outer lacks TOPV, does not reach the top-level
     Outer's) */
  int scope = -1;
  if (elab_path_names_none(c, id, &scope) && scope >= 0) return 0;
  static int asking;
  if (asking) return 1;
  asking = 1;
  int miss = const_path_misses_member(c, id);
  asking = 0;
  return !miss;
}
/* Is NAME sure to be no constant of program class or module k's own table,
   whatever runs: `private_constant :NAME` there is CRuby's NameError
   ("constant K::NAME not defined"), which looks in k's own table only, not
   its ancestors'. Sure only when nothing in the program can write the
   name: no class or module nested in k has it, no constant write of the
   name anywhere (in any scope, also one the qualifying passes renamed to
   `Mod__NAME`), no path written through a dynamic parent, and no
   const_set, autoload or eval that could place it. */
int class_lacks_own_const(Compiler *c, int k, const char *nm) {
  const NodeTable *nt = c->nt;
  if (!nm || k < 0 || k >= c->nclasses || !c->classes[k].name || c->classes[k].is_builtin_const ||
      c->classes[k].is_native_class) return 0;
  size_t nl = strlen(nm);
  for (int j = 0; j < c->nclasses; j++) {
    const char *cn = c->classes[j].name;
    size_t cl = cn ? strlen(cn) : 0;
    if (cn && (sp_streq(class_leaf_name(cn), nm) || sp_streq(cn, nm))) return 0;
    if (cl > nl + 2 && sp_streq(cn + cl - nl, nm) && !strncmp(cn + cl - nl - 2, "__", 2)) return 0;
    const char *rn = c->classes[j].ruby_name_cache;
    size_t rl = rn ? strlen(rn) : 0;
    if (rl > nl + 2 && sp_streq(rn + rl - nl, nm) && !strncmp(rn + rl - nl - 2, "::", 2)) return 0;
  }
  static const NodeKind writes[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
                                     NK_ConstantOperatorWriteNode, NK_ConstantTargetNode };
  for (int i = 0; i < 5; i++)
    NT_FOREACH_KIND(nt, writes[i], w) {
      const char *wn = key_name(c, w);
      size_t wl = wn ? strlen(wn) : 0;
      if (wn && sp_streq(wn, nm)) return 0;
      if (wl > nl + 2 && sp_streq(wn + wl - nl, nm) && !strncmp(wn + wl - nl - 2, "__", 2)) return 0;
    }
  if (program_writes_const_in(c, c->classes[k].name, nm)) return 0;
  const char *kl = class_leaf_name(c->classes[k].name);
  if (kl != c->classes[k].name && program_writes_const_in(c, kl, nm)) return 0;
  if (program_places_const_dynamically(c, nm)) return 0;
  /* an ffi_const defines it */
  for (int i = 0; i < c->n_ffi_consts; i++) if (sp_streq(c->ffi_consts[i].name, nm)) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    /* (an autoload the parser could not turn into a require stays a call) */
    if (cn && (sp_streq(cn, "const_set") || sp_streq(cn, "eval") || sp_streq(cn, "autoload") ||
               sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval") || sp_streq(cn, "instance_eval") ||
               is_send_family(cn)))
      return 0;
  }
  return 1;
}
/* Is call `call`, `private_constant` (or public_constant, deprecate_constant)
   in a body of class k, sure to be Module's builtin, run on k itself? Not
   when the program defines a method of that name anywhere (an extended
   module, a reopened Module, a singleton def) or a method_missing, nor in
   a `class << self` body (its receiver is the singleton class), nor for an
   anonymous class, nor when the program freezes a class or module (a
   frozen one raises FrozenError first). */
int const_visibility_call_is_builtin(Compiler *c, int call, int k) {
  const NodeTable *nt = c->nt;
  const char *dn = nt_str(nt, call, "name");
  if (!dn || k < 0 || k >= c->nclasses || comp_class_anonymous(c, k)) return 0;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && (sp_streq(c->scopes[s].name, dn) || sp_streq(c->scopes[s].name, "method_missing"))) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, other) {
    const char *on = nt_str(nt, other, "name");
    if (!on) continue;
    if (sp_streq(on, "define_method") || sp_streq(on, "alias_method") || sp_streq(on, "define_singleton_method"))
      return 0;
    if (sp_streq(on, "freeze")) {
      int r = nt_ref(nt, other, "receiver");
      NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_SelfNode;
      if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode || rk == NK_SelfNode) return 0;
    }
  }
  int naliases = 0;
  nt_nodes_of_kind(nt, NK_AliasMethodNode, &naliases);
  if (naliases > 0) return 0;
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc)
    if (nt_subtree_contains(nt, sc, call)) return 0;
  return 1;
}
/* The program class a constant or constant path names by its leaf, as
   comp_class_c_name_lookup answers for the name; -1 for a path to a top-level
   class whose parent, a class or module of the program, holds no member of
   that name: an explicit scope does not fall back to Object's constants
   (Holder::Target with Target defined at the top level names nothing,
   #10577). Only a top-level class is checked: a nested one a path reaches
   through a constant write or a compact class header (AS::CoreExt::Err =
   ..., `class Invoice::Line` in a subclass) is a member the walk does not
   list, and so is one a constant holding a module reaches. Any other node
   is its name's. */
LocalVar *comp_const_at(Compiler *c, int node) {
  const char *k = node >= 0 ? const_key_at(c, node) : NULL;
  return k ? comp_const(c, k) : NULL;
}

int const_recv_is_value(Compiler *c, int recv) {
  return nt_is_const_ref_kind(nt_kind(c->nt, recv)) &&
         const_node_class_ref(c, recv) == CLASS_REF_NONE &&
         comp_const_at(c, recv) && !comp_const_undefined(c, recv);
}

static int const_node_class_index_tree(Compiler *c, int id);
/* Is id a class or module header's constant_path? */
static int const_node_names_header(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (the node map of parents, which the table keeps up to date by edit: a node one node alone holds is a
     header's name where that node is a header naming it) */
  const int *pm = nt_parents(nt);
  if (pm && id >= 0 && id < nt->count && id < nt->par_cap && nt->par_nref[id] <= 1) {
    int hp = pm[id];
    return hp >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, hp)) && nt_ref(nt, hp, "constant_path") == id;
  }
  /* (the parent map would answer, but it walks the whole table after each edit; the headers are few) */
  if (!c->hdr_cp || c->hdr_cp_ver != nt->const_ver) {
    int ncl = 0, nmo = 0;
    const int *cl = nt_nodes_of_kind(nt, NK_ClassNode, &ncl);
    const int *mo = nt_nodes_of_kind(nt, NK_ModuleNode, &nmo);
    int *v = sp_xrealloc(c->hdr_cp, sizeof(int) * (size_t)(ncl + nmo + 1));
    int n = 0;
    for (int i = 0; i < ncl; i++) v[n++] = nt_ref(nt, cl[i], "constant_path");
    for (int i = 0; i < nmo; i++) v[n++] = nt_ref(nt, mo[i], "constant_path");
    qsort(v, (size_t)n, sizeof(int), sp_int_cmp);
    c->hdr_cp = v; c->hdr_cp_n = n;
    c->hdr_cp_ver = nt->const_ver;
  }
  return bsearch(&id, c->hdr_cp, (size_t)c->hdr_cp_n, sizeof(int), sp_int_cmp) != NULL;
}
/* The class or module of the program constant node id names, as the load
   record resolves it: a reference where it stands (elab_class_ref_at), a
   header's own name by its header, a builder's write by the class it opens.
   Below 0 when the record does not know (a node a pass made, which it cannot
   place) or the node names none of the program's: the tree's answer below
   is then the one. */
static int const_node_record_class(Compiler *c, int id, int *core) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nt->count) return -2;
  /* a node a pass made (no line of its own) is asked where its source
     stood, when that source has one (elab_class_ref_at's anchor) */
  if (nt_int(nt, id, "node_line", 0) == 0) {
    int src = id;
    for (int d = 0; d < 8 && src >= 0 && nt_int(nt, src, "node_line", 0) == 0; d++) {
      char how = 0; int a = 0, k = 0; unsigned ph = 0;
      src = nt_origin(nt, src, &how, &a, &ph, &k);
    }
    if (src < 0 || nt_int(nt, src, "node_line", 0) == 0) return -2;
  }
  NodeKind ik = nt_kind(nt, id);
  if (ik == NK_ConstantWriteNode || ik == NK_ConstantPathWriteNode) {
    int k = elab_builder_class(c, id);
    return k >= 0 ? k : comp_class_of_def(c, id);
  }
  const int *par = const_node_names_header(c, id) ? comp_parent_map(c) : NULL;
  int hp = par ? par[id] : -1;
  if (hp >= 0 && (nt_is_class_or_mod_kind(nt_kind(nt, hp))) && nt_ref(nt, hp, "constant_path") == id)
    return elab_header_class(c, hp, NULL, NULL);
  return elab_class_ref_at(c, id, core);
}
/* Is recv, typed t, ENV's value as a call's receiver: the constant, or a read
   of a variable that holds ENV and nothing else (TY_ENV)? The ENV arms answer
   from the environment and do not evaluate their receiver, so a receiver that
   runs code (a method answering ENV) is not one. */
int env_value_recv(Compiler *c, int recv, TyKind t) {
  if (recv < 0 || t != TY_ENV) return 0;
  NodeKind k = nt_kind(c->nt, nt_paren_single(c->nt, recv));
  return k == NK_ConstantReadNode || k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode ||
         k == NK_ClassVariableReadNode || k == NK_GlobalVariableReadNode;
}
/* Is class j scope or one of its ancestors: a superclass, or a module one
   of them includes or prepends? */
static int class_scope_reaches(Compiler *c, int scope, int j, int depth) {
  for (int k = scope; k >= 0 && k < c->nclasses && depth < 64; k = c->classes[k].parent, depth++) {
    if (k == j) return 1;
    const ClassInfo *ki = &c->classes[k];
    for (int i = 0; i < ki->nincluded_mods; i++)
      if (class_scope_reaches(c, ki->included_mods[i], j, depth + 1)) return 1;
    for (int i = 0; i < ki->nprepended_mods; i++)
      if (class_scope_reaches(c, ki->prepended_mods[i], j, depth + 1)) return 1;
  }
  return 0;
}
/* Is class k, nested in a namespace, one constant path id finds by its
   leaf only: the record settles that the scope the path names holds no
   such constant, and k's namespace is not that scope or an ancestor of it?
   Also when a segment before it is one (Outer::Deep::Leaf). */
static int const_path_member_elsewhere(Compiler *c, int id, int k) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0) return 0;
  if (nt_kind(nt, par) == NK_ConstantPathNode) {
    int kp = const_node_class_index_tree(c, par);
    if (kp >= 0 && const_path_member_elsewhere(c, par, kp)) return 1;
  }
  int e = c->classes[k].enclosing_class, scope = -1;
  if (e < 0) return 0;
  if (!elab_path_names_none(c, id, &scope) || scope < 0) return 0;
  return !class_scope_reaches(c, scope, e, 0);
}
static int const_node_class_ref_compute(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind ik = nt_kind(nt, id);
  int core = -1;
  int r = const_node_record_class(c, id, &core);
  if (r >= 0) return r;
  /* a copy a pass made of a constant the walk saw (nt_clone_subtree): the
     record answers its source, the read the copy stands for */
  if (r == -2) {
    int src = nt_clone_source(nt, id);
    for (int d = 0; src >= 0 && d < 8; d++) {
      int core2 = -1, rs = const_node_record_class(c, src, &core2);
      if (rs >= 0) return rs;
      if (rs == -1 && core2 >= 0) return comp_class_ref_from_core(c, core2);
      /* (a source the record does not take for a class leaves the copy to
         the name, as before: only a class it names stands for the copy) */
      if (rs != -2) break;
      src = nt_clone_source(nt, src);
    }
  }
  /* a read of a name whose every write the read may see makes one class
     (a header under a run-time condition, read after it): that class */
  if (r == -2) {
    int one = elab_class_ref_one(c, id);
    /* (a copy's read is its source's: a Kernel method's copy in Object reads as the def in Kernel's body does) */
    for (int src = nt_clone_source(nt, id), d = 0; one < 0 && src >= 0 && d < 8; src = nt_clone_source(nt, src), d++)
      one = elab_class_ref_one(c, src);
    if (one >= 0) return one;
  }
  int k = const_node_class_index_tree(c, id);
  if (const_path_builtin_other(c, id, k)) k = -1;
  /* a path the leaf's name finds in another namespace (Outer::Inner read
     in Item, whose own module Outer holds no Inner): the record settles
     that the scope the path names lacks the member, and a scoped read
     does not look past that scope's ancestors */
  if (k >= 0 && const_path_member_elsewhere(c, id, k)) k = -1;
  /* the record resolves the name to the builtin (Object holds no constant of
     the program's by it): only a top-level class of that name can be the
     program's reopening of it, not a nested one that shares its leaf
     (Foo::Process is not Process; Object's body is the top level's) */
  if (core != -1 && k >= 0 && comp_class_in_namespace(c, k)) k = -1;
  /* (`::Foo` is Object's: a namespace's Foo of the same leaf is not it) */
  /* (the record read the node and found no constant of Object's; a node a pass
     made, which writes a class by its leaf, it has not read) */
  if (nt_int(nt, id, "node_line", 0) != 0 && (!nt->orig_lo || id < nt->orig_lo) && ik == NK_ConstantPathNode && nt_ref(nt, id, "parent") < 0 && k >= 0 && comp_class_in_namespace(c, k))
    k = -1;
  if (k >= 0) return k;
  if (core >= 0) return comp_class_ref_from_core(c, core);
  /* Unreopened builtin constant when the load record did not see this node
     (e.g. a synthesized or early-phase node). */
  if (r == -2 && nt_is_const_ref_kind(ik)) {
    const char *key = const_key_at(c, id);
    if (!key || !comp_const(c, key)) {
      int bc = -1;
      if (ik == NK_ConstantReadNode) {
        const char *nm = nt_str(nt, id, "name");
        if (nm) bc = builtin_gated_core_slot(nm);
      } else {
        int par = nt_ref(nt, id, "parent");
        if (par < 0) {
          const char *nm = nt_str(nt, id, "name");
          if (nm) bc = builtin_gated_core_slot(nm);
        } else if (nt_is_const_ref_kind(nt_kind(nt, par))) {
          const char *pnm = nt_str(nt, par, "name");
          int pref = const_node_class_ref(c, par);
          int pcore = comp_class_ref_core(c, pref);
          int pslot = pnm ? builtin_core_class_slot(pnm) : -1;
          const BuiltinClass *pbc = pcore >= 0 ? builtin_class_at(pcore) : NULL;
          const char *lf = nt_str(nt, id, "name");
          if (pbc && lf) {
            char qpath[256];
            snprintf(qpath, sizeof qpath, "%s::%s", pbc->name, lf);
            bc = builtin_gated_core_slot(qpath);
          } else {
            const char *pkey = const_key_at(c, par);
            int par_shadowed = (pref == CLASS_REF_NONE && pkey && comp_const(c, pkey)) ||
                               (pref >= 0 && c->classes[pref].core_slot < 0 &&
                                (comp_class_in_namespace(c, pref) || !is_builtin_reopen(c->classes[pref].name))) ||
                               (pcore >= 0 && pslot >= 0 && pcore != pslot);
            if (!par_shadowed) {
              char path[256] = "";
              const_path_written(nt, id, path, sizeof path);
              if (path[0]) bc = builtin_gated_core_slot(path);
            }
          }
        }
      }
      if (bc >= 0) return comp_class_ref_from_core(c, bc);
    }
  }
  return CLASS_REF_NONE;
}

/* const_node_class_ref's memo before the map is ready (node_class_ready
   0), while the registration reads the load record, which asks a mixin's
   module at each step of a method or constant search: the memo of the
   state now (elab_ref_memo_state: the record made, outside the call plan's
   frame or inside it, each of which reads a map of its own; or one lookup
   the registration's walk asks), or NULL where no answer may be kept. An
   entry is of the state it was made in: the record, the node table, the
   classes, their paths and mixins, the constants, the scopes, the method
   tables, and the map's own explicit stamps and drops (node_class_sets,
   node_class_gen); a change of any of it drops every entry. Not inside an
   inference that records what it reads (imemo_dep_on), which a kept answer
   would not tell. */
static struct NodeClassRecMemo *node_class_rec_memo(Compiler *c) {
  enum { NREC = ELAB_REF_MEMO_N + 12 };
  _Static_assert(NREC <= sizeof c->node_class_rec[0].of / sizeof c->node_class_rec[0].of[0], "NodeClassRecMemo.of");
  unsigned long s[NREC];
  int frame = elab_ref_memo_state(c, s);
  if (imemo_dep_on || !frame) return NULL;
  const NodeTable *nt = c->nt;
  unsigned long *t = s + ELAB_REF_MEMO_N;
  t[0] = nt->version; t[1] = nt->edits; t[2] = (unsigned long)nt->count;
  t[3] = (unsigned long)c->nclasses; t[4] = (unsigned long)c->nconsts; t[5] = comp_class_shape_gen();
  t[6] = (unsigned long)c->mixin_gen; t[7] = comp_class_path_gen(); t[8] = comp_scope_index_gen();
  t[9] = comp_table_gen; t[10] = c->node_class_sets; t[11] = c->node_class_gen;
  struct NodeClassRecMemo *m = &c->node_class_rec[frame - 1];
  if (memcmp(s, m->of, sizeof s)) {
    memcpy(m->of, s, sizeof s);
    if (++m->gen == UINT32_MAX) { memset(m->ep, 0, sizeof(uint32_t) * (size_t)m->cap); m->gen = 1; }
  }
  if (m->cap < nt->count) {
    int cap = nt->count + nt->count / 4 + 64;
    m->v = sp_xrealloc(m->v, sizeof(int) * (size_t)cap);
    m->ep = sp_xrealloc(m->ep, sizeof(uint32_t) * (size_t)cap);
    memset(m->ep + m->cap, 0, sizeof(uint32_t) * (size_t)(cap - m->cap));
    m->cap = cap;
  }
  return m;
}

int const_node_class_ref(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nt->count) return CLASS_REF_NONE;
  NodeKind ik = nt_kind(nt, id);
  if (!nt_is_const_ref_kind(ik) && ik != NK_ConstantWriteNode && ik != NK_ConstantPathWriteNode)
    return CLASS_REF_NONE;
  struct NodeClassRecMemo *rec = c->node_class_ready ? NULL : node_class_rec_memo(c);
  if (rec && rec->ep[id] == rec->gen) return rec->v[id];
  if (c->node_class_ready) {
    unsigned sh = comp_class_shape_gen();
    if (c->node_class_edits != nt->edits || c->node_class_ncls != c->nclasses ||
        c->node_class_nconsts != c->nconsts || c->node_class_shape != sh ||
        c->node_class_mixin != (unsigned)c->mixin_gen) {
      c->node_class_edits = nt->edits;
      c->node_class_ncls = c->nclasses;
      c->node_class_nconsts = c->nconsts;
      c->node_class_shape = sh;
      c->node_class_mixin = (unsigned)c->mixin_gen;
      comp_node_class_invalidate(c);
    }
  }
  if (id < c->node_cap) {
    uint32_t ep = c->node_class_epoch[id];
    if (ep == UINT32_MAX || (c->node_class_ready && ep == c->node_class_gen)) {
      int r = c->node_class[id];
      return CLASS_REF_IS_CORE(r) ? comp_class_ref_from_core(c, CLASS_REF_TO_CORE(r)) : r;
    }
  }
  /* Inherit explicit class stamps (formerly made_class / builtin_ref) across
     nt_clone_subtree without needing every clone site to copy node_class[]. */
  int src = nt_clone_source(nt, id);
  for (int d = 0; src >= 0 && d < 8; d++) {
    if (src < c->node_cap && c->node_class_epoch[src] == UINT32_MAX) {
      int r = c->node_class[src];
      if (id >= c->node_cap) comp_grow_node_arrays(c);
      if (id < c->node_cap) {
        c->node_class[id] = r;
        c->node_class_epoch[id] = UINT32_MAX;
      }
      return CLASS_REF_IS_CORE(r) ? comp_class_ref_from_core(c, CLASS_REF_TO_CORE(r)) : r;
    }
    src = nt_clone_source(nt, src);
  }
  /* Guard against re-entrant resolution of the same constant node (e.g. a
     self-referencing local/constant alias cycle `k = K; K = k` or an unplaced
     mixin whose lookup re-enters its own class). */
  for (int pi = 0; pi < c->node_class_n_prog; pi++)
    if (c->node_class_in_prog[pi] == id) { c->node_class_cuts++; return CLASS_REF_NONE; }
  if (c->node_class_n_prog >= 64) { c->node_class_cuts++; return CLASS_REF_NONE; }
  c->node_class_in_prog[c->node_class_n_prog++] = id;
  unsigned long cuts = c->node_class_cuts;
  uint32_t gen = rec ? rec->gen : 0;
  int res = const_node_class_ref_compute(c, id);
  c->node_class_n_prog--;
  /* (kept before the map is ready only where the state held while it was
     made, and no cycle guard below it answered in its stead: a guard's
     answer stands for the ask in progress, not for the node) */
  if (rec && cuts == c->node_class_cuts && node_class_rec_memo(c) == rec && rec->gen == gen) {
    rec->v[id] = res;
    rec->ep[id] = gen;
  }
  if (c->node_class_ready) {
    if (id >= c->node_cap) comp_grow_node_arrays(c);
    c->node_class[id] = res;
    c->node_class_epoch[id] = c->node_class_gen;
  }
  return res;
}

int const_node_class_index(Compiler *c, int id) {
  int r = const_node_class_ref(c, id);
  return r >= 0 ? r : -1;
}

int const_node_core_class(Compiler *c, int id) {
  return comp_class_ref_core(c, const_node_class_ref(c, id));
}

/* The CORE_* slot a call receiver constant resolves to (directly, through a
   reopening `class File`, or through a constant alias `F = File`), or -1 for
   a non-builtin user class (such as a shadowed nested `Box::File`) or a
   reassigned constant (`Data = Struct.new`). */
int const_recv_core_class(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || recv >= nt->count || !nt_is_const_ref_kind(nt_kind(nt, recv))) return -1;
  int ref = const_node_class_ref(c, recv);
  if (CLASS_REF_IS_CORE(ref)) return CLASS_REF_TO_CORE(ref);
  if (CLASS_REF_IS_PROG(ref)) {
    const ClassInfo *ci = &c->classes[ref];
    if (ci->core_slot >= 0 &&
        (ci->def_node < 0 || nt_is_class_or_mod_kind(nt_kind(nt, ci->def_node))))
      return ci->core_slot;
  }
  return -1;
}

/* The literal block whose value `File.open(path) { |f| ... }` answers, or -1:
   core File's open (desugar_open_block_ensure marks its block when the
   program defines no open or close of File's), with no `next` or `break` in
   the block, which hand out another value (the answer then stays boxed, as
   Mutex#synchronize's does). */
int file_open_answer_block(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  if (call < 0 || call >= nt->count || nt_kind(nt, call) != NK_CallNode) return -1;
  const char *nm = nt_str(nt, call, "name");
  int blk = nt_ref(nt, call, "block");
  if (!nm || !sp_streq(nm, "open") || blk < 0 || nt_kind(nt, blk) != NK_BlockNode ||
      !nt_int(nt, blk, "file_ensure", 0) || const_recv_core_class(c, nt_ref(nt, call, "receiver")) != CORE_FILE ||
      nt_subtree_has_kind(nt, blk, NK_NextNode) || nt_subtree_has_kind(nt, blk, NK_BreakNode))
    return -1;
  return blk;
}

/* The builtin class/module/exception name a constant-reference node resolves
   to (directly or through a constant alias like `S = String`, `F = File`,
   `X = ArgumentError`, `E = Errno::ENOENT`), or NULL when it names a
   non-builtin program class (such as a shadowed nested `Box::File`) or an
   unresolved / non-builtin constant. */
const char *const_node_builtin_name(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nt->count) return NULL;
  NodeKind ik = nt_kind(nt, id);
  if (!nt_is_const_ref_kind(ik)) return NULL;
  int core = const_recv_core_class(c, id);
  if (core >= 0) return core_class_name(core);
  if (const_node_class_ref(c, id) != CLASS_REF_NONE) return NULL;
  /* Unrecorded or non-CORE_* builtin alias (e.g. `E = Errno::EACCES`). */
  const char *key = const_key_at(c, id);
  if (key && !comp_class_c_name_exists(c, key)) {
    const char *real = resolve_class_alias(c, key);
    if (real && !sp_streq(real, key) &&
        !const_path_misses_member(c, id) &&
        (ik != NK_ConstantPathNode || an_const_read_finds(c, id, key)) &&
        (is_builtin_class_name(real) || is_builtin_module_name(real) ||
         is_builtin_exception_name(real)))
      return real;
  }
  return NULL;
}

const char *const_reopen_builtin_name(Compiler *c, int recv) {
  const char *path = const_path_builtin_name(c, recv);
  return path ? path : const_node_builtin_name(c, recv);
}

/* Is RECV the constant Socket::Option (or ::Socket::Option), the runtime's
   option value, where the program declares no Socket of its own? (A class
   or module the program names Socket could hold an Option of its own; an
   Option elsewhere, such as a top-level one, is not Socket::Option.) */
int is_socket_option_const(const NodeTable *nt, int recv) {
  if (recv < 0 || recv >= nt->count || nt_kind(nt, recv) != NK_ConstantPathNode) return 0;
  const char *nm = nt_str(nt, recv, "name");
  if (!nm || !sp_streq(nm, "Option")) return 0;
  int p = nt_ref(nt, recv, "parent");
  if (p < 0) return 0;
  NodeKind pk = nt_kind(nt, p);
  if (!(pk == NK_ConstantReadNode || (pk == NK_ConstantPathNode && nt_ref(nt, p, "parent") < 0))) return 0;
  const char *pn = nt_str(nt, p, "name");
  if (!pn || !sp_streq(pn, "Socket")) return 0;
  for (int id = 0; id < nt->count; id++) {
    const char *dn = class_def_name(nt, id);
    if (dn && sp_streq(dn, "Socket")) return 0;
  }
  return 1;
}

/* The builtin class/module/exception name a call receiver constant resolves
   to: const_node_builtin_name(c, recv) first (which follows aliases and
   refuses shadowed user classes like `Box::File`), falling back to key_name
   for bare/root-anchored non-CORE_* builtin constants (`Addrinfo`, `Monitor`,
   `GzipReader`) that have no program class entry. */
const char *const_recv_builtin_name(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || recv >= nt->count) return NULL;
  NodeKind rk = nt_kind(nt, recv);
  if (!nt_is_const_ref_kind(rk)) return NULL;
  const char *bn = const_node_builtin_name(c, recv);
  if (bn) {
    /* Thread::Mutex / Queue / SizedQueue / ConditionVariable share the
       constructors and class-method arms of their top-level leaf names. */
    if (!strncmp(bn, "Thread::", 8) && is_thread_class_name(bn + 8)) return bn + 8;
    return bn;
  }
  if (const_node_class_ref(c, recv) != CLASS_REF_NONE) return NULL;
  if (rk == NK_ConstantReadNode || (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)) {
    const char *k = const_key_at(c, recv);
    if (k && comp_const(c, k)) return NULL;
    return key_name(c, recv);
  }
  return NULL;
}

/* Is class ci a builtin under the program's name for it: a reopened builtin (`class String; def
   ...`, #3109), or a class the passes made that answers as the builtin wherever Ruby can see it (the
   stand-ins of Object a singleton definition makes, whose Ruby name is Object, which a read of Object
   finds by that name)? A class inside a namespace (`Store::Exception`) is the program's own. */
int class_is_builtin_or_standin(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses || comp_class_in_namespace(c, ci)) return 0;
  const char *rn = c->classes[ci].ruby_name_cache;
  return is_builtin_reopen(c->classes[ci].name) || (rn && !strstr(rn, "::") && is_builtin_reopen(rn));
}

/* Whether a constant read that holds a class alias (`A = Foo`, `S = String`)
   is answered by the class it names rather than by the constant's slot: as
   a call's receiver (`A.equal?(Foo)`, `K.new`), and for an alias of a
   builtin also as the argument of a kind query or a `when` condition. The
   load record names the class (const_node_class_ref); a read it does not
   resolve keeps the slot. */
int const_alias_reads_as_class(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (id < 0 || !nt_is_const_ref_kind(nt_kind(nt, id))) return 0;
  /* A conditional mixin can supply a different class on each run.
     Keep the Class value in its slot until the ancestry is known. */
  if (nt_int(nt, id, "cmx_mod", 0) || nt_pass_flag(nt, id, NT_PF_CMX_BI)) return 0;
  const char *key = const_key_at(c, id);
  if (!key || comp_class_c_name_exists(c, key)) return 0;
  const char *real = resolve_class_alias(c, key);
  if (!real || sp_streq(real, key)) return 0;
  const int *par = nt_parents(nt);
  int p = par[id];
  if (p < 0) return 0;
  int any_class = 0;
  NodeKind pk = nt_kind(nt, p);
  /* (an argument's holder is the call's ArgumentsNode) */
  if (pk == NK_ArgumentsNode) {
    p = par[p];
    if (p < 0) return 0;
    pk = nt_kind(nt, p);
    if (pk != NK_CallNode || nt_ref(nt, p, "receiver") == id) return 0;
  }
  if (pk == NK_CallNode && nt_ref(nt, p, "receiver") == id && nt_kind(nt, par[id]) == NK_CallNode) any_class = 1;
  else if (pk == NK_CallNode) {
    const char *pn = nt_str(nt, p, "name");
    int an; const int *av = nt_call_args(nt, p, &an);
    if (!pn || !is_kind_query(pn) || an != 1 || !av || av[0] != id) return 0;
  }
  else if (pk == NK_WhenNode) {
    int wn = 0; const int *wc = nt_arr(nt, p, "conditions", &wn);
    int found = 0;
    for (int i = 0; i < wn; i++) if (wc[i] == id) found = 1;
    if (!found) return 0;
  }
  else return 0;
  if (!any_class && comp_class_c_name_exists(c, real) && !is_builtin_class_name(real)) return 0;
  return const_node_class_index(c, id) >= 0 || const_node_builtin_name(c, id) != NULL;
}

void comp_build_node_class_map(Compiler *c) {
  const NodeTable *nt = c->nt;
  comp_grow_node_arrays(c);
  c->node_class_ready = 1;
  comp_node_class_invalidate(c);
  const NodeKind CK[2] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int ki = 0; ki < 2; ki++)
    NT_FOREACH_KIND(nt, CK[ki], id)
      (void)const_node_class_ref(c, id);
}
/* The class a constant node names where a raise or a rescue arm matches
   by the class (`raise K`, `rescue K => e`): the one it names, a class
   alias's among them, except a constant some read can run before an
   assignment of (LocalVar.const_early), whose read is CRuby's NameError
   there and is evaluated in its place. -1 for none. */
int const_node_match_class(Compiler *c, int node) {
  NodeKind k = nt_kind(c->nt, node);
  if (!nt_is_const_ref_kind(k)) return -1;
  LocalVar *lv = comp_const_at(c, node);
  if (lv && lv->const_early) return -1;
  return const_node_class_index(c, node);
}
/* The name of the class a raise or a rescue arm matches a constant node by:
   the class it names (const_node_match_class), else the builtin class a
   class alias of the program holds (`XA = ArgumentError`), which the class
   table does not list; NULL for none. */
const char *const_node_match_class_name(Compiler *c, int node) {
  int k = const_node_match_class(c, node);
  if (k >= 0) return c->classes[k].name;
  NodeKind nk = nt_kind(c->nt, node);
  if (!nt_is_const_ref_kind(nk)) return NULL;
  LocalVar *lv = comp_const_at(c, node);
  if (!lv || lv->const_early || !const_path_reaches_leaf_const(c, node)) return NULL;
  const char *key = const_key_at(c, node), *real = key ? resolve_class_alias(c, key) : NULL;
  if (!real || sp_streq(real, key)) return NULL;
  return is_builtin_class_name(real) || is_builtin_exception_name(real) ? real : NULL;
}
/* ...and where it names none, the class by that name or by the name as
   written: a raise and a rescue arm both match an alias of a builtin
   exception, and a path a const_missing hook answers, by the name. -1 for
   none. */
int const_node_match_class_or_named(Compiler *c, int node) {
  int k = const_node_match_class(c, node);
  if (k >= 0) return k;
  const char *n = const_node_match_class_name(c, node);
  if (n) {
    k = comp_builtin_class_named(c, n);
    return const_path_builtin_other(c, node, k) ? -1 : k;
  }
  /* A class alias of the program (`App::Busy = Lib::Busy`) whose read may run
     before its assignment (LocalVar.const_early: a computed const_get, say)
     is not resolved above; the read's own presence test raises the
     NameError, and the arm matches the class the alias table gives it, not
     the alias's name, which no class carries. */
  { const char *key = const_key_at(c, node);
    LocalVar *lv = key ? comp_const_at(c, node) : NULL;
    k = lv && lv->const_early ? resolve_class_alias_id(c, key) : -1;
    if (k >= 0) return const_path_builtin_other(c, node, k) ? -1 : k; }
  char path[512] = "";
  if (nt_kind(c->nt, node) == NK_ConstantPathNode) const_path_written(c->nt, node, path, sizeof path);
  k = path[0] ? comp_class_at_ruby_path(c, path) : -1;
  if (k < 0) {
    const char *lf = nt_str(c->nt, node, "name");
    k = lf ? comp_class_at_ruby_path(c, lf) : -1;
  }
  return const_path_builtin_other(c, node, k) ? -1 : k;
}
/* Is class k, found for path id by its leaf alone, one a compact header
   named under a builtin (`class Regexp::Lexer`, ruby name "Regexp::Lexer")
   while id's parent names a class of the program's that is not that
   builtin? Its ancestors' and mixins' paths were tried before the leaf. */
static int const_path_misses_builtin_leaf(Compiler *c, int id, int k) {
  const NodeTable *nt = c->nt;
  const char *rn = c->classes[k].ruby_name_cache;
  const char *sep = rn ? strstr(rn, "::") : NULL;
  if (!sep || strstr(sep + 2, "::") || c->classes[k].enclosing_class >= 0) return 0;
  char head[128];
  size_t hl = (size_t)(sep - rn);
  if (hl >= sizeof head) return 0;
  memcpy(head, rn, hl); head[hl] = 0;
  if (!is_builtin_class_name(head) && !is_builtin_module_name(head)) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0 || !nt_is_const_ref_kind(nt_kind(nt, par))) return 0;
  int pci = const_node_class_index(c, par);
  if (pci < 0 || pci >= c->nclasses || comp_class_ref_core(c, pci) >= 0) return 0;
  const char *prn = class_ruby_name(c, pci);
  return prn && !sp_streq(prn, head);
}
static int const_node_class_index_tree(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *key = const_key_at(c, id);
  int k = -1;
  int skip_written_path = 0;
  if (nt_kind(nt, id) == NK_ConstantPathNode) {
    int par = nt_ref(nt, id, "parent");
    if (par >= 0 && !nt_is_const_ref_kind(nt_kind(nt, par))) {
      if (key) k = comp_class_c_name_lookup(c, key);
    } else if (par >= 0) {
      /* Resolve through `par`'s resolved class (handling nested namespaces like
         `App::Host` shadowing top-level `::Host` as well as parent aliases like
         `FoldOuter::METHOD_PARENT::Child`) before falling back to written path. */
      int pci = const_node_class_index(c, par);
      const char *lf = nt_str(nt, id, "name");
      if (pci >= 0 && lf) {
        if (comp_class_in_namespace(c, pci) && nt_kind(nt, par) == NK_ConstantReadNode)
          skip_written_path = 1;
        for (int a = pci, d = 0; k < 0 && a >= 0 && a < c->nclasses && d <= c->nclasses; a = c->classes[a].parent, d++) {
          const char *prn = class_ruby_name(c, a);
          if (prn) {
            char cand[512];
            if (snprintf(cand, sizeof cand, "%s::%s", prn, lf) < (int)sizeof cand)
              k = comp_class_at_ruby_path(c, cand);
          }
          if (k < 0 && a == comp_core_class(c, CORE_OBJECT))
            k = comp_class_at_ruby_path(c, lf);
          for (int m = c->classes[a].nincluded_mods - 1; k < 0 && m >= 0; m--) {
            int mi = c->classes[a].included_mods[m];
            const char *mrn = mi >= 0 && mi < c->nclasses ? class_ruby_name(c, mi) : NULL;
            if (mrn) {
              char cand[512];
              if (snprintf(cand, sizeof cand, "%s::%s", mrn, lf) < (int)sizeof cand)
                k = comp_class_at_ruby_path(c, cand);
            }
          }
        }
      }
      if (k < 0 && !skip_written_path) {
        char path[512] = "";
        const_path_written(nt, id, path, sizeof path);
        if (path[0]) k = comp_class_at_ruby_path(c, path);
      }
    } else {
      char path[512] = "";
      const_path_written(nt, id, path, sizeof path);
      if (path[0]) k = comp_class_at_ruby_path(c, path);
    }
  }
  int by_key = k < 0;
  if (k < 0 && key) k = comp_class_at_ruby_path(c, key);
  if (k < 0 && key) k = comp_class_c_name_lookup(c, key);
  /* (a class a compact header put under a builtin, `class Regexp::Lexer`,
     keeps its leaf as its own name: a path under a class of the program's
     that holds no such member, `Parser::Lexer`, does not name it, and
     raises NameError as in CRuby) */
  if (by_key && k >= 0 && nt_kind(nt, id) == NK_ConstantPathNode && const_path_misses_builtin_leaf(c, id, k)) return -1;
  /* a class alias the alias table resolves (`K = k`, k holding a Class.new);
     a path's only where its scope holds the alias (a builtin's, `class
     Exception; EA = Al2; end` read as ArgumentError::EA, among them) */
  if (k < 0) {
    int ak = key ? resolve_class_alias_id(c, key) : -1;
    if (ak < 0) return k;
    if (nt_kind(nt, id) != NK_ConstantPathNode) return ak;
    return const_path_misses_member(c, id) || builtin_scope_lacks_member(c, id) ? -1 : ak;
  }
  /* (a class named under another by a compact header carries that name,
     ruby_name_cache, P::Foo for `class AliasP::Foo`, with no enclosing
     class; nor is a native struct, whose module the walk does not list it in) */
  if (k < 0 || (c->classes[k].enclosing_class < 0 && c->classes[k].ruby_name_cache) ||
      c->classes[k].is_native_class || nt_kind(nt, id) != NK_ConstantPathNode) return k;
  /* (nor a path whose leaf the qualifying pass found a member for and
     renamed, qc_orig_name: module M; A = Foo; end makes M::A Foo, renamed
     to the alias's class afterwards) */
  if (nt_str(nt, id, "qc_orig_name") || const_key_differs(c, id)) return builtin_scope_lacks_member(c, id) ? -1 : k;
  /* (a parent that is a class's own name, not a constant holding one:
     AliasP = P; AliasP::Foo is P::Foo, which the walk does not follow) */
  int par = nt_ref(nt, id, "parent");
  NodeKind pk = par >= 0 ? nt_kind(nt, par) : NK_NilNode;
  const char *pn = nt_is_const_ref_kind(pk) ? const_key_at(c, par) : NULL;
  if (!pn || comp_const(c, pn)) return k;
  int pk2 = const_node_class_index(c, par);
  /* (a parent the lexical lookup does not find, Outer::Deep read in a
     class whose own Outer lacks Deep: the class of that C name, so the
     membership check below still answers the miss) */
  if (pk2 < 0) pk2 = comp_class_c_name_lookup(c, pn);
  if (is_object_class_name(pn) && (pk2 < 0 || !comp_class_in_namespace(c, pk2))) return k;
  /* (a builtin scope the program never reopened has no class entry,
     String::Foo) */
  if (pk2 < 0) return builtin_scope_lacks_member(c, id) ? -1 : k;
  /* (nor a constant the parent holds by that name, a value constant the
     walk does not list: module Rhs; Leaf = Lhs::Leaf; end) */
  const char *nm = const_key_at(c, id);
  int *cands, ncands = comp_const_tail_cands(c, nm, &cands);
  int owned = comp_class_owned_const(c, pk2, nm, cands, ncands);
  free(cands);
  if (owned >= 0) return k;
  return const_path_misses_member(c, id) ? -1 : k;
}
/* The class or module of the program a constant path names, by the
   membership walk above (A::B where two modules each nest a B, renamed
   apart): -1 when it names none, or one the walk cannot list. */
int const_path_class(Compiler *c, int id) {
  if (nt_kind(c->nt, id) != NK_ConstantPathNode) return -1;
  int missing = 0;
  int k = const_path_scope(c, id, &missing);
  return missing ? -1 : k;
}
/* Does the constant or constant path segment name a builtin: a builtin
   class, module or exception (Encoding, Thread::Mutex, Errno::ENOENT), or a
   constant of a builtin class or module the compiler reads (Float::INFINITY,
   File::SEPARATOR, Encoding::UTF_8)? Defined, though nothing the program
   writes has the name. */
static int builtin_const_name(const char *n) {
  return n && (sp_streq(n, "Errno") || is_builtin_class_name(n) || is_builtin_module_name(n) || is_builtin_exception_name(n));
}
int const_seg_builtin(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  const char *nm = nt_str(nt, id, "name");
  if (!nm || (!nt_is_const_ref_kind(k))) return 0;
  int par = k == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  if (par < 0) return builtin_const_name(nm);
  NodeKind pk = nt_kind(nt, par);
  if (!nt_is_const_ref_kind(pk)) return 0;
  const char *pn = nt_str(nt, par, "name");
  if (!pn) return 0;
  char qn[256];
  snprintf(qn, sizeof qn, "%s::%s", pn, nm);
  if (builtin_const_name(qn)) return 1;
  /* (Math's constants through a program class that includes Math: Calc::PI) */
  if (bop_math_const_c_expr(nm) && comp_const_path_on_math(c, par)) return 1;
  return builtin_const_name(pn) && infer_cext_builtin_constant(c, id);
}
/* Does the program define a class or module whose own name is `leaf`, nested
   in another (Frame::JSON::Encoding)? Inside it, `leaf::X` can name it. */
static int program_nests_class_named(Compiler *c, const char *leaf) {
  size_t ll = strlen(leaf);
  for (int k = 0; k < c->nclasses; k++) {
    const char *n = c->classes[k].name;
    size_t l = n ? strlen(n) : 0;
    if (l > ll + 2 && sp_streq(n + l - ll, leaf) && !strncmp(n + l - ll - 2, "::", 2)) return 1;
    n = c->classes[k].c_name;
    l = n ? strlen(n) : 0;
    if (l > ll + 2 && sp_streq(n + l - ll, leaf) && !strncmp(n + l - ll - 2, "__", 2)) return 1;
  }
  return 0;
}
/* Is class j's own (leaf) name `leaf`? A nested class may carry its path
   (`Frame::JSON::Encoding`, or `Frame__JSON__Encoding` once qualified). */
static int class_leaf_is(Compiler *c, int j, const char *leaf) {
  size_t ll = strlen(leaf);
  const char *n = c->classes[j].name;
  size_t l = n ? strlen(n) : 0;
  if (l == ll && sp_streq(n, leaf)) return 1;
  if (l > ll + 2 && sp_streq(n + l - ll, leaf) && !strncmp(n + l - ll - 2, "::", 2)) return 1;
  n = c->classes[j].c_name;
  l = n ? strlen(n) : 0;
  return l > ll + 2 && sp_streq(n + l - ll, leaf) && !strncmp(n + l - ll - 2, "__", 2);
}
/* Does node `id` sit inside a namespace that holds its own class or module
   `leaf` (in AS::JSON, or a class nested in it, `Encoding` is
   AS::JSON::Encoding)? The enclosing body and the classes around it stand
   for the lexical scopes. Without the class-body map, any nested `leaf`
   counts. */
static void ensure_encl_children(Compiler *c) {
  AnUtilCaches *au = an_util_caches(c);
  unsigned pgen = comp_class_path_gen();
  if (au->encl.nclasses == c->nclasses && au->encl.pgen == pgen) return;
  int nc = c->nclasses;
  if (nc > au->encl.cap) {
    int cap = au->encl.cap ? au->encl.cap : 64;
    while (cap < nc) cap *= 2;
    au->encl.head = sp_xrealloc(au->encl.head, sizeof(int) * (size_t)cap);
    au->encl.next = sp_xrealloc(au->encl.next, sizeof(int) * (size_t)cap);
    au->encl.cap = cap;
  }
  for (int i = 0; i < nc; i++) au->encl.head[i] = -1;
  for (int j = nc - 1; j >= 0; j--) {
    int e = c->classes[j].enclosing_class;
    if (e >= 0 && e < nc) { au->encl.next[j] = au->encl.head[e]; au->encl.head[e] = j; }
    else au->encl.next[j] = -1;
  }
  au->encl.nclasses = nc; au->encl.pgen = pgen;
}

static int lexically_sees_nested(Compiler *c, int id, const char *leaf) {
  if (!c->node_cbody || id >= c->node_cap) return program_nests_class_named(c, leaf);
  ensure_encl_children(c);
  AnUtilCaches *au = an_util_caches(c);
  int d = 0;
  for (int k = c->node_cbody[id]; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].enclosing_class, d++) {
    for (int j = au->encl.head[k]; j >= 0; j = au->encl.next[j])
      if (class_leaf_is(c, j, leaf)) return 1;
    /* (or a constant of that name the namespace writes, `IO = Flags` in App) */
    if (program_writes_const_in(c, c->classes[k].name, leaf)) return 1;
  }
  return 0;
}
/* Is class k a constant of a namespace `leaf` nested in a scope around node
   `id` (App::IO::WaitReadable for `IO::WaitReadable` written in App)? */
static int class_in_lexical_nested(Compiler *c, int id, const char *leaf, int k) {
  int p = c->classes[k].enclosing_class;
  if (p < 0 || p >= c->nclasses || !class_leaf_is(c, p, leaf)) return 0;
  if (!c->node_cbody || id >= c->node_cap) return 1;
  int d = 0;
  for (int e = c->node_cbody[id]; e >= 0 && e < c->nclasses && d < 64; e = c->classes[e].enclosing_class, d++)
    if (c->classes[p].enclosing_class == e) return 1;
  return 0;
}
static int program_gives_builtin_const(Compiler *c, const char *nm);
/* Returns 1 when constant path id is a builtin's path (IO::WaitReadable,
   File::Stat) and class k, which the lookup found by the path's leaf, is a
   program class with another Ruby name (T::WaitReadable, T::Stat). The
   caller then uses the builtin. Returns 0 when the Ruby name of k is the
   whole path, as for `class Enumerator::Chain`, which reopens the builtin.
   For a path listed in lib/sp_builtin_classes.h (IO::WaitReadable) or an
   Errno path (Errno::EACCES), the function also returns 0 when k is a
   constant of a namespace App::IO nested where the path is written
   (App::IO::WaitReadable), except for a path from
   the top level (::IO::WaitReadable). For another builtin path (File::Stat),
   the function also returns 0 when the program can define the leaf in the
   builtin: a module App::File nested where the path is written, a class
   header or write of the path, a module mixed into a builtin, or a
   const_set. */
int const_path_builtin_other(Compiler *c, int id, int k) {
  const NodeTable *nt = c->nt;
  if (k < 0 || id < 0 || nt_kind(nt, id) != NK_ConstantPathNode) return 0;
  int par = nt_ref(nt, id, "parent");
  int root = par >= 0 && ((nt_kind(nt, par) == NK_ConstantPathNode && nt_ref(nt, par, "parent") < 0) ||
                           nt_int(nt, par, "root_anchored", 0));
  const char *pn = par >= 0 && (root || nt_kind(nt, par) == NK_ConstantReadNode) ? nt_str(nt, par, "name") : NULL;
  const char *nm = nt_str(nt, id, "name"), *rn = class_ruby_name(c, k);
  char qn[256];
  if (!pn || !nm || snprintf(qn, sizeof qn, "%s::%s", pn, nm) >= (int)sizeof qn || (rn && sp_streq(rn, qn))) return 0;
  if (builtin_core_class_slot(qn) >= 0 || !strncmp(qn, "Errno::", 7)) return root || !class_in_lexical_nested(c, id, pn, k);
  /* qc_orig_name is the leaf the program wrote when a pass renamed the
     path to the alias's class (M::A to Foo) */
  const char *wn = nt_str(nt, id, "qc_orig_name"), *ln = class_leaf_name(wn ? wn : nm);
  return class_leaf_is(c, k, ln) && const_path_in_closed_builtin(c, id) && !program_gives_builtin_const(c, ln) &&
         !program_places_const_dynamically(c, ln) && !program_opens_path(c, pn, nm);
}
/* `P::NAME` where P is a builtin class or module: NAME is P's own constant,
   never a program constant that shares the leaf name (the leaf-keyed table
   answered M::Flags::BINARY for Encoding::BINARY), unless the program writes
   NAME into P, or P is a class and NAME a constant of a module Object has
   (a top-level include, Kernel). Object is not one: its constants are the
   top-level ones. Nor is a P the path names lexically: one nested in a
   namespace the path is written in. */
/* Does builtin PN have a constant NM of its own? */
static int builtin_has_const(Compiler *c, const char *pn, const char *nm) {
  char q[192];
  snprintf(q, sizeof q, "%s::%s", pn, nm);
  return builtin_const_name(q) || builtin_scoped_const_type(c, -1, pn, nm) != TY_UNKNOWN;
}
/* Does the builtin class P (not a module, not BasicObject) reach NAME as
   every class does, through the modules Object has: one the top level
   includes, one `class Object` includes or prepends, or Kernel, where
   P has none of its own? */
static int builtin_class_sees_object_const(Compiler *c, const char *pn, const char *nm) {
  if (is_builtin_module_name(pn) || sp_streq(pn, "BasicObject") || builtin_has_const(c, pn, nm)) return 0;
  int sub = -1;
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (class_may_have_const(c, c->toplevel_includes[i], nm, &sub, 1)) return 1;
  int obj = comp_core_class(c, CORE_OBJECT), ker = comp_core_class(c, CORE_KERNEL);
  for (int i = 0; obj >= 0 && i < c->classes[obj].nincluded_mods; i++)
    if (class_may_have_const(c, c->classes[obj].included_mods[i], nm, &sub, 1)) return 1;
  for (int i = 0; obj >= 0 && i < c->classes[obj].nprepended_mods; i++)
    if (class_may_have_const(c, c->classes[obj].prepended_mods[i], nm, &sub, 1)) return 1;
  return ker >= 0 && class_may_have_const(c, ker, nm, &sub, 1);
}
/* Does a module the program mixes into builtin PN (`class Range; include Mixed; end`) hold constant NM, where PN has
   none of its own, which comes first (Float::MAX)? (One mixed into a class above it is not asked: the read of
   Integer::X does not find what Numeric includes.) */
static int builtin_mixin_has_const(Compiler *c, const char *pn, const char *nm) {
  int k = comp_class_at_ruby_path(c, pn), sub = -1;
  if (k < 0 || c->classes[k].nincluded_mods + c->classes[k].nprepended_mods == 0) return 0;
  if (builtin_has_const(c, pn, nm)) return 0;
  for (int i = 0; k >= 0 && i < c->classes[k].nincluded_mods; i++)
    if (class_may_have_const(c, c->classes[k].included_mods[i], nm, &sub, 1)) return 1;
  for (int i = 0; k >= 0 && i < c->classes[k].nprepended_mods; i++)
    if (class_may_have_const(c, c->classes[k].prepended_mods[i], nm, &sub, 1)) return 1;
  return 0;
}
int const_path_in_closed_builtin(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0) return 0;
  NodeKind pk = nt_kind(nt, par);
  /* `Encoding::X` or `::Encoding::X` */
  if (!(pk == NK_ConstantReadNode || (pk == NK_ConstantPathNode && nt_ref(nt, par, "parent") < 0)))
    return 0;
  const char *pn = key_name(c, par), *nm = key_name(c, id);
  if (!pn || !nm || sp_streq(pn, "Object")) return 0;
  if (!builtin_const_name(pn)) return 0;
  if (comp_const(c, pn)) return 0;
  /* the walks below look at the whole program: once per path while the
     tree and the class table stay as they are */
  static signed char *memo; static int memo_cap, memo_ncls; static unsigned memo_ver, memo_mixins;
  if (nt->version != memo_ver || c->nclasses != memo_ncls || c->mixin_gen != memo_mixins || nt->count > memo_cap) {
    if (nt->count > memo_cap) {
      memo_cap = nt->count * 2;
      free(memo);
      memo = sp_xmalloc((size_t)memo_cap);
    }
    memset(memo, -1, (size_t)memo_cap);
    memo_ver = nt->version; memo_ncls = c->nclasses; memo_mixins = c->mixin_gen;
  }
  /* (`::Process::X` names the builtin whatever a namespace around it nests: no lexical lookup) */
  int root = (pk == NK_ConstantPathNode && nt_ref(nt, par, "parent") < 0) || nt_int(nt, par, "root_anchored", 0);
  if (memo[id] < 0) {
    /* (a write into it: by the leaf of a namespace for a path that sees a nested module of the name;
       for `::X`, or a bare path that sees none, the record's constant on the class X resolves to,
       which a nested module is not) */
    int top = root || !lexically_sees_nested(c, id, pn);
    int core = -1, ci = top ? elab_class_ref_at(c, par, &core) : -1;
    int writes = !top ? program_writes_const_in(c, pn, nm)
                 : ci >= 0 ? elab_const_owned_key(c, ci, nm) != NULL
                 : core >= 0 ? program_writes_core_const(c, core, nm) : program_writes_const_in(c, pn, nm);
    memo[id] = (signed char)(top && !writes && !builtin_class_sees_object_const(c, pn, nm) &&
                             !builtin_mixin_has_const(c, pn, nm));
  }
  return memo[id];
}
/* Can the path write `t` (`Q::NAME = v`) define NAME where a lookup
   through class k finds it: Q is k, an ancestor of k, or a module one of
   them includes? `::NAME = v` writes the top level; a Q the program has no
   class for counts, as it may be any of them. */
static int const_path_write_reaches(Compiler *c, int t, int k) {
  const NodeTable *nt = c->nt;
  int q = nt_ref(nt, t, "parent");
  if (q < 0) return 0;
  NodeKind qk = nt_kind(nt, q);
  const char *qn = nt_is_const_ref_kind(qk) ? nt_str(nt, q, "name") : NULL;
  int qi = qn ? const_node_class_index(c, q) : -1;
  if (qi < 0) return 1;
  for (int a = k, d = 0; a >= 0 && a < c->nclasses && d < 64; a = c->classes[a].parent, d++)
    if (comp_mixes_in(c, a, qi, 0)) return 1;
  return 0;
}
/* The constant writes by the key written (const_key_at), for the tree as
   it is: per key, the constant writes (list 0), the targets of the path
   writes (list 1) and the plain `K::X = v` writes (list 2), chained through
   next, newest first. Held by the
   Compiler (c->const_writes): const_path_misses_toplevel, the builtin
   names and a constant read's nil question each walked every write. */
struct ConstWrites {
  const NodeTable *nt; unsigned cver; unsigned long csets; int gen, nclasses;
  ANameHash names;
  int *head[3], cap, *next, next_cap;
  int *listed, nlisted, clisted;
  /* by the name const_single_write asks, path writes under their last name: the writes counted, and the
     plain or top-level path write among them */
  ANameHash last;
  int *last_n, *last_w, last_cap;
};
void const_writes_free(Compiler *c) {
  struct ConstWrites *cw = c->const_writes;
  if (!cw) return;
  anh_free(&cw->names);
  free(cw->head[0]); free(cw->head[1]); free(cw->head[2]); free(cw->next); free(cw->listed);
  anh_free(&cw->last); free(cw->last_n); free(cw->last_w); free(cw);
  c->const_writes = NULL;
}
static void cw_add(struct ConstWrites *cw, int list, const char *nm, int node) {
  if (!nm || node < 0 || node >= cw->next_cap || cw->next[node] != -2) return;
  int k = anh_find(&cw->names, nm);
  if (k < 0) {
    anh_add(&cw->names, nm); k = cw->names.n - 1;
    if (k >= cw->cap) {
      cw->cap = cw->cap ? cw->cap * 2 : 64;
      for (int l = 0; l < 3; l++) {
        cw->head[l] = sp_xrealloc(cw->head[l], sizeof(int) * (size_t)cw->cap);
      }
    }
    cw->head[0][k] = cw->head[1][k] = cw->head[2][k] = -1;
  }
  cw->next[node] = cw->head[list][k];
  cw->head[list][k] = node;
  if (cw->nlisted >= cw->clisted) {
    cw->clisted = cw->clisted ? cw->clisted * 2 : 64;
    cw->listed = sp_xrealloc(cw->listed, sizeof(int) * (size_t)cw->clisted);
  }
  cw->listed[cw->nlisted++] = node;
}
static void cw_count(struct ConstWrites *cw, const char *nm, int write) {
  if (!nm) return;
  int k = anh_find(&cw->last, nm);
  if (k < 0) {
    anh_add(&cw->last, nm); k = cw->last.n - 1;
    if (k >= cw->last_cap) {
      cw->last_cap = cw->last_cap ? cw->last_cap * 2 : 64;
      cw->last_n = sp_xrealloc(cw->last_n, sizeof(int) * (size_t)cw->last_cap);
      cw->last_w = sp_xrealloc(cw->last_w, sizeof(int) * (size_t)cw->last_cap);
    }
    cw->last_n[k] = 0; cw->last_w[k] = -1;
  }
  cw->last_n[k]++;
  if (write >= 0) cw->last_w[k] = write;
}
/* The index, rebuilt only when constant-write/target nodes or key mappings changed */
static struct ConstWrites *const_writes_of(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (!c->const_writes) c->const_writes = sp_xcalloc(1, sizeof *c->const_writes);
  struct ConstWrites *cw = c->const_writes;
  int kgen = elab_const_keys_gen(c);
  if (cw->nt != nt || cw->cver != nt->const_ver || cw->gen != kgen ||
      cw->csets != c->node_class_sets || cw->nclasses != c->nclasses) {
    anh_free(&cw->names); memset(&cw->names, 0, sizeof cw->names);
    for (int i = 0; i < cw->nlisted; i++) cw->next[cw->listed[i]] = -2;
    cw->nlisted = 0;
    if (nt->count > cw->next_cap) {
      int ncap = cw->next_cap ? cw->next_cap * 2 : 256;
      while (ncap < nt->count) ncap *= 2;
      cw->next = sp_xrealloc(cw->next, sizeof(int) * (size_t)ncap);
      for (int n = cw->next_cap; n < ncap; n++) cw->next[n] = -2;
      cw->next_cap = ncap;
    }
    cw->nt = nt; cw->cver = nt->const_ver; cw->gen = kgen;
    cw->csets = c->node_class_sets; cw->nclasses = c->nclasses;
    static const NodeKind writes[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
                                       NK_ConstantOperatorWriteNode, NK_ConstantTargetNode };
    anh_free(&cw->last); memset(&cw->last, 0, sizeof cw->last);
    for (int i = 0; i < 5; i++)
      NT_FOREACH_KIND(nt, writes[i], w) {
        const char *key = const_key_at(c, w);
        cw_add(cw, 0, key, w);
        if (writes[i] != NK_ConstantTargetNode) cw_count(cw, key, writes[i] == NK_ConstantWriteNode ? w : -1);
      }
    NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
      int t = nt_ref(nt, w, "target");
      if (t < 0) continue;
      /* `::Impl = v` and `Object::Impl = v` write the constant `Impl = v` does at the top level */
      int par = nt_ref(nt, t, "parent");
      int top = par < 0 || (nt_is_const_ref_kind(nt_kind(nt, par)) && nt_ref(nt, par, "parent") < 0 &&
                            nt_name_is(nt, par, SYM_OBJECT));
      cw_count(cw, nt_str(nt, t, "name"), top ? w : -1);
    }
    static const NodeKind paths[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                      NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
    for (int i = 0; i < 4; i++)
      NT_FOREACH_KIND(nt, paths[i], w) {
        int t = nt_ref(nt, w, "target");
        if (t >= 0) cw_add(cw, 1, const_key_at(c, t), t);
      }
    NT_FOREACH_KIND(nt, NK_ConstantPathTargetNode, t) cw_add(cw, 1, const_key_at(c, t), t);
    NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) cw_add(cw, 2, const_key_at(c, w), w);
    /* a self-alias write the desugaring dropped keeps its target */
    for (int i = 0; i < nt->ndropped_targets; i++) {
      int t = nt->dropped_targets[i];
      if (t >= 0) cw_add(cw, 1, nt_str(nt, t, "name"), t);
    }
  }
  return cw;
}
int const_writes_single(Compiler *c, const char *name) {
  struct ConstWrites *cw = const_writes_of(c);
  int k = name ? anh_find(&cw->last, name) : -1;
  return k >= 0 && cw->last_n[k] == 1 ? cw->last_w[k] : -1;
}
int const_writes_head(Compiler *c, const char *key) {
  struct ConstWrites *cw = const_writes_of(c);
  int k = key ? anh_find(&cw->names, key) : -1;
  return k < 0 ? -1 : cw->head[0][k];
}
int const_path_writes_head(Compiler *c, const char *key) {
  struct ConstWrites *cw = const_writes_of(c);
  int k = key ? anh_find(&cw->names, key) : -1;
  return k < 0 ? -1 : cw->head[2][k];
}
int const_writes_next(Compiler *c, int node) {
  return c->const_writes->next[node];
}
/* The names the program gives to builtin scopes, built once per tree and
   class table (the key const_path_in_closed_builtin keeps): a body of a
   reopened builtin (Object's are the top level's), a `B::NAME = v` path
   write or a dropped self-alias into one, a class nested in one, a module
   mixed into one with its own members. A constant the program puts into
   Exception is reached as StandardError::NAME and ArgumentError::NAME, into
   Comparable as String::NAME, into Enumerable as Array::NAME: the ancestors
   of a builtin without constants are builtins too, and the program's
   reopenings are all they can add. */
struct BuiltinGiven { const NodeTable *nt; unsigned ver, mixins; int ncls, ncon, dynamic; const int *cbody; ANameHash names; };
void builtin_given_free(Compiler *c) {
  if (!c->builtin_given) return;
  anh_free(&c->builtin_given->names);
  free(c->builtin_given);
  c->builtin_given = NULL;
}
static void builtin_given_build(Compiler *c, struct BuiltinGiven *g) {
  const NodeTable *nt = c->nt;
  char *held = sp_xcalloc((size_t)(c->nclasses ? c->nclasses : 1), 1);
  for (int j = 0; j < c->nclasses; j++)
    if (c->classes[j].is_builtin_const && c->classes[j].name && !is_object_class_name(c->classes[j].name)) held[j] = 1;
  /* a mixin the class table did not record, wherever it stands (a method
     body, a condition, a block, the top level, which is Object's): a module
     it names counts as mixed into every builtin, and a computed one gives
     any name, as a write through a dynamic parent does. The table records
     the calls the load phase applies (LrMixin.applied) */
  char *rec = sp_xcalloc((size_t)(nt->count > 0 ? nt->count : 1), 1);
  for (int j = 0; j < c->nclasses; j++) {
    int nm = 0;
    const LrMixin *mx = elab_class_mixins(c, j, &nm);
    for (int i = 0; i < nm; i++) if (mx[i].applied && mx[i].node >= 0 && mx[i].node < nt->count) rec[mx[i].node] = 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int a = !rec[id] && nt_name_has(nt, id, BN_P_IS_MIXIN_CALL) ? nt_ref(nt, id, "arguments") : -1, an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      if (!nt_is_const_ref_kind(ak)) { g->dynamic = 1; continue; }
      /* (the node's class follows an alias, as the alias chain did) */
      int m = const_node_class_index(c, av[i]);
      if (m >= 0) held[m] = 1;
    }
  }
  for (int pass = 0; pass < 32; pass++) {      /* modules mixed into a builtin, and into those */
    int grew = 0;
    for (int j = 0; j < c->nclasses; j++) {
      if (!held[j] && !c->classes[j].is_builtin_const) continue;
      const ClassInfo *kj = &c->classes[j];
      for (int i = 0; i < kj->nincluded_mods + kj->nprepended_mods; i++) {
        int m = i < kj->nincluded_mods ? kj->included_mods[i] : kj->prepended_mods[i - kj->nincluded_mods];
        if (m >= 0 && m < c->nclasses && !held[m]) held[m] = grew = 1;
      }
    }
    if (!grew) break;
  }
  for (int j = 0; j < c->nclasses; j++) {
    int e = c->classes[j].enclosing_class;
    if (e >= 0 && held[e] && c->classes[j].name) anh_add(&g->names, class_leaf_name(c->classes[j].name));
  }
  ANameHash held_names = { 0 };
  for (int j = 0; j < c->nclasses; j++)
    if (held[j] && c->classes[j].name) anh_add(&held_names, c->classes[j].name);
  for (int i = 0; i < c->nconsts; i++) {       /* a body constant is keyed OWNER__NAME */
    const char *key = c->consts[i].name, *sep = NULL, *own = key;
    for (const char *p = key; (p = strstr(p, "__")) != NULL; p += 2) { own = sep ? sep + 2 : key; sep = p; }
    if (!sep || sep == key) continue;
    char ob[256];
    snprintf(ob, sizeof ob, "%.*s", (int)(sep - own), own);
    if (anh_has(&held_names, ob)) anh_add(&g->names, sep + 2);
  }
  anh_free(&held_names);
  const struct ConstWrites *cw = const_writes_of(c);
  for (int i = 0; i < cw->names.n; i++) {
    /* a constant written in such a body, by the name the program wrote (a
       class alias, `SA = Foo`, included) */
    for (int w = cw->head[0][i]; w >= 0 && c->node_cbody; w = cw->next[w]) {
      int o = w < c->node_cap ? c->node_cbody[w] : -1;
      if (o >= 0 && held[o]) anh_add(&g->names, nt_str(nt, w, "name"));
    }
    for (int t = cw->head[1][i]; t >= 0; t = cw->next[t]) {
      int q = nt_ref(nt, t, "parent");
      NodeKind qk = q >= 0 ? nt_kind(nt, q) : NK_NilNode;
      const char *qn = nt_is_const_ref_kind(qk) ? nt_str(nt, q, "name") : NULL;
      int qi = qn ? const_node_class_index(c, q) : -1;
      if (qn && is_object_class_name(qn)) continue;
      if (!qn || qi < 0 || held[qi] || c->classes[qi].is_builtin_const) anh_add(&g->names, cw->names.key[i]);
    }
  }
  free(rec);
  free(held);
}
/* stale when the tree, the class table, a mixin recorded after the classes
   were counted (c->mixin_gen) or the class-body map changed */
static int program_gives_builtin_const(Compiler *c, const char *nm) {
  struct BuiltinGiven *g = c->builtin_given;
  if (!g) {
    g = c->builtin_given = sp_xcalloc(1, sizeof *g);
    if (!g) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  const NodeTable *nt = c->nt;
  int hit = g->nt == nt && g->ncls == c->nclasses && g->ncon == c->nconsts &&
            g->mixins == c->mixin_gen && g->cbody == c->node_cbody &&
            g->ver == nt->version;
  if (!hit) {
    anh_free(&g->names);
    memset(&g->names, 0, sizeof g->names);
    g->dynamic = 0;
    g->nt = nt; g->ver = nt->version;
    g->ncls = c->nclasses; g->ncon = c->nconsts; g->mixins = c->mixin_gen; g->cbody = c->node_cbody;
    builtin_given_build(c, g);
  }
  return g->dynamic || anh_has(&g->names, nm);
}
/* `P::NAME` through a builtin class, module or exception P without
   constants of its own (is_constless_builtin_name: String, Comparable,
   StandardError), NAME a top-level class of the program: no member of P
   unless the program gives NAME to P (const_path_in_closed_builtin: its
   body, a path write, a lexically nested namesake) or to any builtin scope
   (program_gives_builtin_const), or a write through a dynamic parent may
   place it. A builtin with constants (File, Process, Float) lists members
   the compiler has no table of, so its paths keep the leaf's class. */
static int builtin_scope_lacks_member(Compiler *c, int seg) {
  const NodeTable *nt = c->nt;
  if (!const_path_in_closed_builtin(c, seg)) return 0;
  const char *pn = nt_str(nt, nt_ref(nt, seg, "parent"), "name"), *nm = nt_str(nt, seg, "name");
  /* the name the program wrote, a collision key (Holds__Qux) by its leaf */
  const char *wn = nt_str(nt, seg, "qc_orig_name");
  nm = class_leaf_name(wn ? wn : nm);
  /* a top-level class (or alias of one), by the key the node reads */
  const char *key = const_key_at(c, seg);
  int k = comp_class_at_ruby_path(c, key);
  const char *alias_target = NULL;
  if (k < 0 && key) {
    k = resolve_class_alias_id(c, key);
    if (k < 0) alias_target = resolve_class_alias(c, key);
  }
  if (!is_constless_builtin_name(pn)) return 0;
  /* a top-level builtin class or module (Array::String, or an alias of one)
     is no member either, unless the program reopens it or gives it its own entry */
  int top_builtin = k < 0 &&
                    ((!strchr(nm, ':') && builtin_class_id(nm) != 0 &&
                      !(sp_streq(pn, "BasicObject") && sp_streq(nm, "BasicObject"))) ||
                     (alias_target && builtin_class_id(alias_target) != 0));
  /* a compact header defined under this builtin (`module Comparable::Ext`,
     `class IO::Buffer`) has enclosing_class == -1 and carries its Ruby path
     in ruby_name_cache: it IS a member of pn */
  if (k >= 0 && c->classes[k].ruby_name_cache) {
    size_t pl = strlen(pn);
    if (strncmp(c->classes[k].ruby_name_cache, pn, pl) == 0 &&
        c->classes[k].ruby_name_cache[pl] == ':' &&
        c->classes[k].ruby_name_cache[pl + 1] == ':' &&
        sp_streq(c->classes[k].ruby_name_cache + pl + 2, nm)) return 0;
  }
  if (!top_builtin && (k < 0 || c->classes[k].enclosing_class >= 0)) return 0;
  return !program_gives_builtin_const(c, nm) && !program_places_const_dynamically(c, nm);
}
/* `P::NAME` where P is a class or module of the program (not Object) and
   NAME is a constant the program writes only at the top level: Object's
   constant, which a path through another class or module does not reach
   (CRuby's NameError since 2.5), where the leaf-keyed table answered it.
   A NAME written in any body, or through a path, is left to the table. */
/* `P::NAME` where P is a class or module of the program and NAME is a
   constant the nearest class of P's superclass chain that holds it makes
   private (`private_constant :NAME` in its body, and no `public_constant`
   of the name beside it): CRuby's NameError, "private constant K::NAME
   referenced", K the class that holds it. The message is written to `msg`.
   A lexical read (`NAME` in K's body) and const_get read such a constant;
   only a read through a scope raises. A placed path read ignores later visibility changes. */
static int const_visibility_names(const NodeTable *nt, int call, const char *nm) {
  int an = 0;
  const int *av = call_args(nt, call, &an);
  for (int i = 0; av && i < an; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    const char *s = ak == NK_SymbolNode ? nt_str(nt, av[i], "value") : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
    if (s && sp_streq(s, nm)) return 1;
  }
  return 0;
}
int const_path_private(Compiler *c, int id, char *msg, size_t msg_n) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode || !c->node_cbody) return 0;
  /* (a path that is `Object.const_get("P::A")` rewritten reads it, and so
     does one the reopening of a builtin class spelled bare and the desugar
     qualified: that read is lexical, inside the class) */
  if (nt_int(nt, id, "const_get_read", 0) || nt_int(nt, id, "lexical_read", 0)) return 0;
  int par = nt_ref(nt, id, "parent");
  NodeKind pk = par >= 0 ? nt_kind(nt, par) : NK_NilNode;
  if (!nt_is_const_ref_kind(pk)) return 0;
  /* A folded path still reads its qualifiers first. Report the first
     private segment before considering the leaf or a call's operands. */
  if (pk == NK_ConstantPathNode && const_path_private(c, par, msg, msg_n)) return 1;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  return const_class_private_at(c, const_node_class_index(c, par), nm, id, msg, msg_n);
}
/* The same for a read of `nm` through class `ci` (a path's scope, or the
   class a value holds): 1, with CRuby's message in `msg`, when the nearest
   class of ci's superclass chain that holds nm makes it private. */
/* const_class_private_at's question of one class or module k: 1 when k makes
   nm private (msg set), 0 when k holds nm otherwise (the lookup ends
   there), -1 when the lookup goes on past k */
static int const_one_private(Compiler *c, int k, const char *nm, int site, char *msg, size_t msg_n) {
  const NodeTable *nt = c->nt;
  if (k < 0 || k >= c->nclasses) return -1;
  LoadPoint at = elab_point_of(c, site);
  /* Only a private declaration known to run before this read can
     supersede an earlier public one. Without that proof (including
     reads in methods), keep the unordered visibility rule. */
  int priv = -1, possible = 0;
  for (int id = an_calls_named_first(c, "private_constant"); id >= 0; id = an_calls_named_next(id)) {
    if (id >= c->node_cap || c->node_cbody[id] != k || nt_ref(nt, id, "receiver") >= 0 || !const_visibility_names(nt, id, nm)) continue;
    LoadPoint p = elab_point_of(c, id);
    int order = elab_cmp(p, at);
    if (order == PROG_AFTER) continue;
    possible = 1;
    if (order != PROG_BEFORE || elab_point_may(c, id) || elab_point_partial(c, id)) continue;
    if (priv < 0 || elab_cmp(p, elab_point_of(c, priv)) == PROG_AFTER) priv = id;
  }
  if (possible) {
    for (int id = an_calls_named_first(c, "public_constant"); id >= 0; id = an_calls_named_next(id)) {
      if (id >= c->node_cap || c->node_cbody[id] != k || nt_ref(nt, id, "receiver") >= 0 || !const_visibility_names(nt, id, nm)) continue;
      LoadPoint p = elab_point_of(c, id);
      if (priv < 0 || (elab_cmp(p, at) != PROG_AFTER &&
                       elab_cmp(p, elab_point_of(c, priv)) != PROG_BEFORE)) return 0;
    }
    snprintf(msg, msg_n, "private constant %s::%s referenced", class_ruby_name(c, k), nm);
    return 1;
  }
  if (site >= 0) {
    int own = elab_const_own_at(c, k, nm, at, NULL);
    if (own != ELAB_UNKNOWN) return own == ELAB_YES ? 0 : -1;
  }
  int holds = 0;
  /* a nearer class that holds the name answers the read with its own */
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, wid) {
    const char *wn = nt_str(nt, wid, "name");
    if (wn && sp_streq(wn, nm) && wid < c->node_cap && c->node_cbody[wid] == k) holds = 1;
  }
  for (int x = 0; x < c->nclasses && !holds; x++) {
    int dn = c->classes[x].def_node;
    const char *xn = dn >= 0 ? nt_str(nt, nt_ref(nt, dn, "constant_path"), "name") : NULL;
    if (xn && sp_streq(xn, nm) && dn < c->node_cap && c->node_cbody[dn] == k) holds = 1;
  }
  return holds ? 0 : -1;
}
int const_class_private_at(Compiler *c, int ci, const char *nm, int site, char *msg, size_t msg_n) {
  const NodeTable *nt = c->nt;
  if (!c->node_cbody || !nm) return 0;
  int named = 0;
  for (int id = an_calls_named_first(c, "private_constant"); id >= 0 && !named; id = an_calls_named_next(id))
    named = const_visibility_names(nt, id, nm);
  if (!named) return 0;
  if (site >= 0) {
    int owner = elab_const_path_owner_at(c, ci, nm, site);
    if (owner >= 0) return const_one_private(c, owner, nm, site, msg, msg_n) == 1;
  }
  for (int k = ci, d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++) {
    /* the class's own table, then its prepended modules, then its included
       ones, the last included first, as the constant lookup walks them: a
       constant lives in the class, not in the origin a prepend puts after
       the prepended modules, so its own table comes first */
    const ClassInfo *ki = &c->classes[k];
    int r = const_one_private(c, k, nm, site, msg, msg_n);
    if (r >= 0) return r;
    for (int i = ki->nprepended_mods - 1; i >= 0; i--) {
      r = const_one_private(c, ki->prepended_mods[i], nm, site, msg, msg_n);
      if (r >= 0) return r;
    }
    for (int i = ki->nincluded_mods - 1; i >= 0; i--) {
      r = const_one_private(c, ki->included_mods[i], nm, site, msg, msg_n);
      if (r >= 0) return r;
    }
  }
  return 0;
}
int const_path_is_private(Compiler *c, int id) {
  char msg[512];
  return const_path_private(c, id, msg, sizeof msg);
}
int const_path_misses_toplevel(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode || !c->node_cbody) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0) return 0;
  NodeKind pk = nt_kind(nt, par);
  if (!nt_is_const_ref_kind(pk)) return 0;
  const char *pn = nt_str(nt, par, "name"), *nm = const_key_at(c, id);
  if (!pn || !nm || sp_streq(pn, "Object") || const_node_class_index(c, par) < 0 || comp_const(c, pn)) return 0;
  /* the writes of NAME alone: walking every write of the program for each
     path was a tenth of a large program's analysis */
  const struct ConstWrites *cw = const_writes_of(c);
  int ni = anh_find(&cw->names, nm);
  if (ni < 0) return 0;
  int top = 0;
  for (int w = cw->head[0][ni]; w >= 0; w = cw->next[w]) {
    if (w >= c->node_cap || c->node_cbody[w] >= 0) return 0;
    top = 1;
  }
  int k = const_node_class_index(c, par);
  for (int t = cw->head[1][ni]; t >= 0; t = cw->next[t])
    if (const_path_write_reaches(c, t, k)) return 0;
  return top;
}
/* The SystemCallError family, by builtin name: SystemCallError, the Errno
   classes and the IO wait-readiness classes under them. Its #initialize
   builds the message from the class's errno (syserr_initialize). */
int is_syserr_family_name(const char *n) {
  if (!n) return 0;
  return sp_streq(n, "SystemCallError") || strncmp(n, "Errno::", 7) == 0 ||
         (strncmp(n, "IO::E", 5) == 0 && strstr(n, "Wait") && is_builtin_exception_name(n));
}
/* CRuby's Errno constants with their numbers, NOERROR first, in CRuby's
   order (lib/sp_errno_names.h): a name this platform's <errno.h> lacks has
   number 0, Errno::NOERROR's. The numbers are the C library's, so the
   compiler reads its own <errno.h>, the one the program's runtime is built
   against. */
static const struct { const char *name; int num; } ERRNO_ROWS[] = {
  { "Errno::NOERROR", 0 },
#define SP_ERRNO(n) { "Errno::" #n, n },
#define SP_ERRNO_0(n) { "Errno::" #n, 0 },
#include "../lib/sp_errno_names.h"
#undef SP_ERRNO
#undef SP_ERRNO_0
};
enum { N_ERRNO_ROWS = (int)(sizeof ERRNO_ROWS / sizeof ERRNO_ROWS[0]) };
static int errno_row(const char *n) {
  for (int i = 0; n && i < N_ERRNO_ROWS; i++)
    if (strcmp(n, ERRNO_ROWS[i].name) == 0) return i;
  return -1;
}
/* Is Errno::N one of CRuby's Errno constants (ENOENT, NOERROR, ECHRNG)? */
int errno_const_listed(const char *n) {
  char q[96];
  if (!n || strlen(n) + 8 > sizeof q) return 0;
  snprintf(q, sizeof q, "Errno::%s", n);
  return errno_row(q) >= 0;
}
const char *const_node_errno_name(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_ConstantPathNode) return NULL;
  int par = nt_ref(nt, v, "parent");
  const char *leaf = nt_str(nt, v, "name");
  if (par < 0 || !leaf) return NULL;
  NodeKind pk = nt_kind(nt, par);
  const char *pnm = (pk == NK_ConstantReadNode || (pk == NK_ConstantPathNode && nt_ref(nt, par, "parent") < 0))
                    ? nt_str(nt, par, "name") : NULL;
  if (!pnm) return NULL;
  char q[96];
  if (strlen(pnm) + 2 + strlen(leaf) >= sizeof q) return NULL;
  snprintf(q, sizeof q, "%s::%s", pnm, leaf);
  int r = errno_row(q);
  /* A write to the leaf can replace the builtin exception with a value
     whose class is unknown. The static errno table cannot resolve it. */
  if (r < 0 || program_writes_const_in(c, pnm, leaf)) return NULL;
  const char *pkey = const_key_at(c, par);
  int pref = const_node_class_ref(c, par);
  int shadowed = (pref >= 0 && (comp_class_in_namespace(c, pref) || !sp_streq(c->classes[pref].name, pnm))) ||
                 (pref == CLASS_REF_NONE && pkey && comp_const(c, pkey));
  return shadowed ? NULL : ERRNO_ROWS[r].name;
}
/* The Errno:: class a name stands for. CRuby defines one class per errno
   number: a later name whose number an earlier class already has is a
   constant for that class, so on Linux Errno::EOPNOTSUPP *is* Errno::ENOTSUP
   (both 95) while on macOS (102, 45) they are two classes, and a name the
   platform lacks is Errno::NOERROR. Returns the canonical name, or n. */
const char *errno_canonical_name(const char *n) {
  int r = n && strncmp(n, "Errno::", 7) == 0 ? errno_row(n) : -1;
  if (r < 0) return n;
  for (int i = 0; i < r; i++)
    if (ERRNO_ROWS[i].num == ERRNO_ROWS[r].num) return ERRNO_ROWS[i].name;
  return n;
}

/* Defined here rather than in codegen_util.c so the id and the name
   predicates cannot disagree; codegen_internal.h still declares it. */
/* The builtin class above a builtin a program can subclass, as the generated
   sp_builtin_superclass table answers it (the exception chain is asked of
   the runtime instead): File is an IO, the numbers are Numeric, everything
   else sits under Object (-116). */
int builtin_class_parent_id(int id) {
  switch (id) {
    case -121: return -120;                                    /* File -> IO */
    case -100: case -101: case -131: case -142: return -113;   /* -> Numeric */
    default: return -116;
  }
}

int builtin_class_id(const char *name) {
  const BuiltinClass *r = builtin_row(name);
  return r ? r->id : 0;
}
/* Is name a builtin class or module of the table: one with an id, or one
   its class value carries by name alone (Errno::ENOENT)? */
int builtin_class_known(const char *name) {
  return name && builtin_row(name) != NULL;
}
/* The builtin a constant path names whole (`Errno::ENOENT`, `File::Stat`,
   whose leaves name no builtin): the table's own name, NULL for a path that
   is none or a node that is no path. */
const char *const_path_builtin_name(const Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_ConstantPathNode) return NULL;
  const char *leaf = nt_str(nt, n, "name");
  char q[256]; size_t o = leaf ? strlen(leaf) : 0;
  if (!leaf || o >= sizeof q) return NULL;
  memcpy(q, leaf, o + 1);
  int any = 0;
  for (int par = nt_ref(nt, n, "parent"); par >= 0; par = nt_ref(nt, par, "parent")) {
    NodeKind pk = nt_kind(nt, par);
    const char *pn = nt_str(nt, par, "name");
    if (!pn || !nt_is_const_ref_kind(pk)) return NULL;
    size_t pl = strlen(pn);
    if (o + pl + 2 >= sizeof q) return NULL;
    memmove(q + pl + 2, q, o + 1); memcpy(q, pn, pl); q[pl] = ':'; q[pl + 1] = ':';
    o += pl + 2; any = 1;
    if (pk == NK_ConstantReadNode) break;
  }
  const BuiltinClass *r = any ? builtin_row(q) : NULL;
  if (r) return r->name;
  if (!any || !is_builtin_exception_name(q)) return NULL;
  /* (an Errno class the table has no row for: named by the exception names) */
  static char **interned; static int ninterned, cap;
  for (int i = 0; i < ninterned; i++) if (sp_streq(interned[i], q)) return interned[i];
  SP_VEC_ENSURE(interned, cap, ninterned + 1, 16);
  return interned[ninterned++] = sp_xstrdup(q);
}
/* The cls_id a builtin's class value carries in the program (the id of the
   constant naming it), -1 for a name the table gives none. */
int builtin_class_val_id(const char *name) {
  int id = builtin_class_id(name);
  return id ? id : -1;
}
/* The builtin exception a class's superclass node `sc` names, or NULL. A
   path is read whole first: `class E < Errno::ENOENT` names Errno::ENOENT,
   which its leaf "ENOENT" is not, so the class was taken for a plain object
   and `raise E` failed. A path whose whole name is no builtin keeps the
   leaf reading it always had (`::StandardError`, `Mod::RuntimeError`). The
   result is a stable string: the qualified forms are interned here. */
const char *superclass_builtin_exc_name(const Compiler *c, const NodeTable *nt, int sc) {
  const char *sty = sc >= 0 ? nt_type(nt, sc) : NULL;
  NodeKind sk = nt_kind(nt, sc);
  if (!sty) return NULL;
  int is_read = sk == NK_ConstantReadNode, is_path = sk == NK_ConstantPathNode;
  if (!is_read && !is_path) return NULL;
  /* a non-reopen program class (e.g. `Store::Exception` shadowing builtin
     `Exception`) is not a builtin exception superclass */
  int sci = const_node_class_index((Compiler *)c, sc);
  if (sci >= 0 && (comp_class_in_namespace(c, sci) || !is_builtin_reopen(c->classes[sci].name)))
    return NULL;
  const char *leaf = key_name(c, sc);
  if (!leaf) return NULL;
  if (is_path) {
    char q[256]; size_t o = strlen(leaf);
    if (o < sizeof q) {
      memcpy(q, leaf, o + 1);
      int ok = 1, any = 0;
      for (int par = nt_ref(nt, sc, "parent"); par >= 0; par = nt_ref(nt, par, "parent")) {
        NodeKind pk = nt_kind(nt, par);
        const char *pn = nt_str(nt, par, "name");
        if (!pn || (!nt_is_const_ref_kind(pk))) { ok = 0; break; }
        size_t pl = strlen(pn);
        if (o + pl + 2 >= sizeof q) { ok = 0; break; }
        memmove(q + pl + 2, q, o + 1); memcpy(q, pn, pl); q[pl] = ':'; q[pl + 1] = ':';
        o += pl + 2; any = 1;
        if (pk == NK_ConstantReadNode) break;
      }
      if (ok && any && is_builtin_exception_name(q)) {
        /* grows: a full table would send the name to the leaf reading
           below, and "ENOENT" alone names no exception */
        static char **interned; static int ninterned, cap;
        for (int i = 0; i < ninterned; i++) if (sp_streq(interned[i], q)) return interned[i];
        SP_VEC_ENSURE(interned, cap, ninterned + 1, 16);
        return interned[ninterned++] = sp_xstrdup(q);
      }
    }
  }
  if (is_builtin_exception_name(leaf)) return leaf;
  /* a constant the program assigned from one (`MyErr = StandardError;
     class E < MyErr`): the alias chain is followed to the builtin it
     names, at most once per constant (a cycle ends); without it the class
     was taken for a plain object and `raise E` was the TypeError */
  {
    const char *src = is_read ? leaf : const_key_at((Compiler *)c, sc);
    for (int d = 0; src && d <= c->nconsts; d++) {
      int v = const_alias_value((Compiler *)c, src);
      /* (one named by its path, `Err = JSON::ParserError`) */
      const char *pn = v >= 0 && const_node_class_index((Compiler *)c, v) < 0 ? const_path_builtin_name(c, v) : NULL;
      if (pn && is_builtin_exception_name(pn)) return pn;
      src = v >= 0 ? const_key_at((Compiler *)c, v) : NULL;
      if (src && is_builtin_exception_name(src)) return src;
    }
  }
  return NULL;
}
int class_inherits_builtin_exception(Compiler *c, int ci) {
  for (int k = ci; k >= 0; k = c->classes[k].parent)
    if (superclass_builtin_exc_name(c, c->nt, class_def_super(c->nt, c->classes[k].def_node)))
      return 1;
  return 0;
}
int an_re_has_captures(const char *src) {
  if (!src) return 0;
  int in_class = 0;
  for (const char *p = src; *p; p++) {
    if (*p == '\\') { if (p[1]) p++; continue; }
    /* a `(` inside a `[...]` character class is a literal paren, not a group
       (`/[()]/` has no captures) (#2912) */
    if (in_class) { if (*p == ']') in_class = 0; continue; }
    if (*p == '[') { in_class = 1; continue; }
    if (*p == '(') {
      if (p[1] != '?') return 1;
      /* (?<name>...) and (?'name'...) are named CAPTURE groups
         ((?<=..)/(?<!..) lookbehinds are not) */
      if (p[1] == '?' && p[2] == '<' && p[3] != '=' && p[3] != '!') return 1;
      if (p[1] == '?' && p[2] == 0x27) return 1;
    }
  }
  return 0;
}
/* The literal a Regexp local holds where it is read at `read`: the one
   pattern every write to the local in the read's scope assigns, or -1. A
   local is its scope's, so two methods' `r` are two locals (they were
   resolved by name, and the second method matched with the first's
   pattern). Each write must be a statement of the scope's own body, and the
   read come after the first: one under a condition, in a loop, a block or a
   rescue may not have run, and the local is nil until one has (`re = /a/ if
   flag` read where flag is false). A local written twice (`r = /a/ ... r = /b/`, or again in
   a block) holds whichever write ran last, which no one literal names. A
   parameter holds its caller's. Only looks: inference (an_regex_lit_src)
   and codegen (re_lit_node) both ask it, so a type rule and the emit arm
   agree on which patterns are static. */
int an_regex_local_lit(Compiler *c, int read) {
  const NodeTable *nt = c->nt;
  const char *nm = read >= 0 ? nt_str(nt, read, "name") : NULL;
  Scope *sc = nm ? comp_scope_of(c, read) : NULL;
  LocalVar *lv = sc ? scope_local(sc, nm) : NULL;
  if (!lv || lv->is_param || lv->is_block_param) return -1;
  const int *par = nt_parents((NodeTable *)nt);
  int found = -1, first = -1;
  for (int k = an_local_stores_first(c, nm); k >= 0; k = an_local_stores_next(c, nm, k)) {
    NodeKind kk = nt_kind(nt, k);
    if (comp_scope_of(c, k) != sc) continue;
    int v = kk == NK_LocalVariableWriteNode ? nt_ref(nt, k, "value") : -1;
    if (v < 0 || nt_kind(nt, v) != NK_RegularExpressionNode) return -1;
    int up = par[k], owner = up >= 0 ? par[up] : -1;
    NodeKind ok = owner >= 0 ? nt_kind(nt, owner) : NK_NONE;
    if (up < 0 || nt_kind(nt, up) != NK_StatementsNode ||
        !(ok == NK_DefNode || ok == NK_ProgramNode || ok == NK_BlockNode || ok == NK_LambdaNode ||
          ok == NK_ClassNode || ok == NK_ModuleNode || ok == NK_SingletonClassNode) ||
        comp_scope_of(c, up) != sc)
      return -1;
    if (first < 0) first = k;
    if (found >= 0 &&
        (nt_regexp_opts(nt, v) != nt_regexp_opts(nt, found) ||
         !sp_streq(nt_str(nt, v, "unescaped"), nt_str(nt, found, "unescaped"))))
      return -1;
    if (found < 0) found = v;
  }
  return found >= 0 && read > first ? found : -1;
}
/* The source text of the regex literal behind `nid`, or NULL when the pattern
   is only known at run time (an interpolated literal, a `Regexp.new(s)` call,
   a method's return). Deliberately mirrors codegen's re_lit_index resolution
   -- a bare literal, a constant bound to one (`PAT = /re/[.freeze]`), or a
   regex-typed local bound to one (an_regex_local_lit, which both share) -- so a type rule here and the emit arm there
   agree on which patterns are statically visible. Unlike re_lit_index this
   only looks, never registers a pattern slot, so it is safe to call during
   inference. */
const char *an_regex_lit_src(Compiler *c, int nid) {
  const NodeTable *nt = c->nt;
  if (nid < 0) return NULL;
  NodeKind ty_k = nt_kind(nt, nid);
  if (ty_k == NK_NONE) return NULL;
  if (ty_k == NK_RegularExpressionNode) return nt_str(nt, nid, "unescaped");
  int want_const = nt_is_const_ref_kind(ty_k);
  int want_local = ty_k == NK_LocalVariableReadNode && infer_type(c, nid) == TY_REGEX;
  if (!want_const && !want_local) return NULL;
  const char *nm = nt_str(nt, nid, "name");
  if (!nm) return NULL;
  if (want_local) {
    int lit = an_regex_local_lit(c, nid);
    return lit >= 0 ? nt_str(nt, lit, "unescaped") : NULL;
  }
  for (int k = 0; k < nt->count; k++) {
    NodeKind kk = nt_kind(nt, k);
    if (kk == NK_NONE) continue;
    if (kk != NK_ConstantWriteNode && kk != NK_ConstantPathWriteNode) continue;
    const char *kn = nt_str(nt, k, "name");
    if (!kn || !sp_streq(kn, nm)) continue;
    int v = nt_ref(nt, k, "value");
    if (v >= 0 && nt_kind(nt, v) == NK_CallNode &&
        nt_name_is(nt, v, SYM_FREEZE))
      v = nt_ref(nt, v, "receiver");
    if (v >= 0 && nt_kind(nt, v) == NK_RegularExpressionNode)
      return nt_str(nt, v, "unescaped");
  }
  return NULL;
}
/* Passes that asked "the calls named m" walked every call per ask (rubys/roundhouse#72). */
static ANameHash g_cn_names;
static unsigned g_cn_names_gen;   /* moves where g_cn_names is made again, not where it grows */
static int *g_cn_first, *g_cn_next, *g_cn_prev, *g_cn_last, *g_cn_bucket, g_cn_cap;
static const NodeTable *g_cn_nt;
static unsigned g_cn_ver;
static int g_cn_cnt = -1;
static int cn_bucket_get(const char *nm) {
  int k = anh_find(&g_cn_names, nm);
  if (k < 0) {
    anh_add(&g_cn_names, nm); k = g_cn_names.n - 1;
    if (k >= g_cn_cap) {
      g_cn_cap *= 2;
      g_cn_first = sp_xrealloc(g_cn_first, sizeof(int) * (size_t)g_cn_cap);
      g_cn_last = sp_xrealloc(g_cn_last, sizeof(int) * (size_t)g_cn_cap);
    }
    g_cn_first[k] = g_cn_last[k] = -1;
  }
  return k;
}
/* call `id` onto its name's chain, at the end: the chains are ascending */
static void cn_add(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return;
  int k = cn_bucket_get(nm);
  int prev = g_cn_last[k];
  g_cn_prev[id] = prev;
  g_cn_next[id] = -1;
  g_cn_bucket[id] = k;
  if (prev < 0) g_cn_first[k] = id;
  else g_cn_next[prev] = id;
  g_cn_last[k] = id;
}
static void cn_unlink(int id) {
  int k = g_cn_bucket[id];
  if (k < 0) return;
  int p = g_cn_prev[id], nx = g_cn_next[id];
  if (p >= 0) g_cn_next[p] = nx; else g_cn_first[k] = nx;
  if (nx >= 0) g_cn_prev[nx] = p; else g_cn_last[k] = p;
  g_cn_prev[id] = g_cn_next[id] = g_cn_bucket[id] = -1;
}
static void cn_insert_sorted(int id, int k) {
  if (k < 0) return;
  int first = g_cn_first[k], last = g_cn_last[k];
  g_cn_bucket[id] = k;
  if (first < 0) {
    g_cn_first[k] = g_cn_last[k] = id;
    g_cn_prev[id] = g_cn_next[id] = -1;
    return;
  }
  if (id > last) {
    g_cn_prev[id] = last; g_cn_next[id] = -1;
    g_cn_next[last] = id; g_cn_last[k] = id;
    return;
  }
  if (id < first) {
    g_cn_prev[id] = -1; g_cn_next[id] = first;
    g_cn_prev[first] = id; g_cn_first[k] = id;
    return;
  }
  int cur;
  if (id - first <= last - id) {
    cur = first;
    while (cur >= 0 && cur < id) { NT_WORK(); cur = g_cn_next[cur]; }
    /* insert before cur */
    int p = g_cn_prev[cur];
    g_cn_prev[id] = p; g_cn_next[id] = cur;
    if (p >= 0) g_cn_next[p] = id; else g_cn_first[k] = id;
    g_cn_prev[cur] = id;
  }
  else {
    cur = last;
    while (cur >= 0 && cur > id) { NT_WORK(); cur = g_cn_prev[cur]; }
    /* insert after cur */
    int nx = g_cn_next[cur];
    g_cn_prev[id] = cur; g_cn_next[id] = nx;
    g_cn_next[cur] = id;
    if (nx >= 0) g_cn_prev[nx] = id; else g_cn_last[k] = id;
  }
}
int an_calls_named_first(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  if (!name) return -1;
  int edited = nt->low_edited_id;
  int watched = g_cn_nt == nt && nt->low_mark == g_cn_cnt;
  if (watched && edited == NT_LOW_UNCHANGED && g_cn_cnt == nt->count && g_cn_ver == nt->version) {
    int k = anh_find(&g_cn_names, name);
    return k >= 0 ? g_cn_first[k] : -1;
  }
  if (watched && nt->count >= g_cn_cnt && (edited == NT_LOW_UNCHANGED || edited >= 0)) {
    for (int i = 0; edited >= 0 && i < nt->nlow_ids; i++) {
      int e = nt->low_ids[i];
      const char *nm = nt_kind(nt, e) == NK_CallNode ? nt_str(nt, e, "name") : NULL;
      int k = nm ? cn_bucket_get(nm) : -1;
      if (k != g_cn_bucket[e]) {
        cn_unlink(e);
        cn_insert_sorted(e, k);
      }
    }
    if (nt->count > g_cn_cnt) {
      g_cn_next = sp_xrealloc(g_cn_next, sizeof(int) * (size_t)nt->count);
      g_cn_prev = sp_xrealloc(g_cn_prev, sizeof(int) * (size_t)nt->count);
      g_cn_bucket = sp_xrealloc(g_cn_bucket, sizeof(int) * (size_t)nt->count);
      for (int id = g_cn_cnt; id < nt->count; id++)
        g_cn_next[id] = g_cn_prev[id] = g_cn_bucket[id] = -1;
      for (int id = g_cn_cnt; id < nt->count; id++)
        if (nt_kind(nt, id) == NK_CallNode) cn_add(nt, id);
    }
    if (edited >= 0 || nt->count > g_cn_cnt) {
      g_cn_cnt = nt->count;
      nt_low_watch((NodeTable *)nt);
    }
    g_cn_ver = nt->version;
    int k = anh_find(&g_cn_names, name);
    return k >= 0 ? g_cn_first[k] : -1;
  }
  if (!watched || edited != NT_LOW_UNCHANGED || g_cn_ver != nt->version || g_cn_cnt != nt->count) {
    anh_free(&g_cn_names); memset(&g_cn_names, 0, sizeof g_cn_names); g_cn_names_gen++;
    free(g_cn_first); free(g_cn_next); free(g_cn_prev); free(g_cn_last); free(g_cn_bucket);
    g_cn_cap = 64;
    int nn = nt->count > 0 ? nt->count : 1;
    g_cn_first = sp_xmalloc(sizeof(int) * (size_t)g_cn_cap);
    g_cn_last = sp_xmalloc(sizeof(int) * (size_t)g_cn_cap);
    g_cn_next = sp_xmalloc(sizeof(int) * (size_t)nn);
    g_cn_prev = sp_xmalloc(sizeof(int) * (size_t)nn);
    g_cn_bucket = sp_xmalloc(sizeof(int) * (size_t)nn);
    for (int id = 0; id < nn; id++) g_cn_next[id] = g_cn_prev[id] = g_cn_bucket[id] = -1;
    int ncall = 0;
    const int *calls = nt_nodes_of_kind(nt, NK_CallNode, &ncall);
    for (int i = 0; i < ncall; i++) cn_add(nt, calls[i]);
    g_cn_nt = nt; g_cn_ver = nt->version;
    g_cn_cnt = nt->count;
    nt_low_watch((NodeTable *)nt);
  }
  int k = anh_find(&g_cn_names, name);
  return k >= 0 ? g_cn_first[k] : -1;
}
int an_calls_named_next(int id) { return (id >= 0 && id < g_cn_cnt) ? g_cn_next[id] : -1; }
/* A Symbol or String argument's text, or NULL. */
int an_plain_const_name(const char *s) {
  if (!s || s[0] < 'A' || s[0] > 'Z') return 0;
  while (isalnum((unsigned char)*s) || *s == '_' || (unsigned char)*s >= 0x80) s++;   /* (any character past ASCII may be in a name) */
  return !*s;
}
const char *an_literal_name(const NodeTable *nt, int node) {
  NodeKind k = node >= 0 ? nt_kind(nt, node) : NK_NONE;
  if (!nt_is_str_or_sym_kind(k)) return NULL;
  const char *v = nt_str(nt, node, "value");
  if (!v) v = nt_str(nt, node, "unescaped");
  /* (a String literal as the parser gives it holds its text as content) */
  return v ? v : nt_str(nt, node, "content");
}
/* A bare visibility word (`private`, `module_function`, no receiver and no
   argument): the visibility (BVIS_*) it gives the defs after it in its
   statement list, a class or module body's, else 0. It defines nothing of its
   own: in a method's body it only warns. */
int an_visibility_word(const NodeTable *nt, int id) {
  return nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && nt_ref(nt, id, "arguments") < 0 &&
         nt_ref(nt, id, "block") < 0 ? visibility_of_name(nt_str(nt, id, "name")) : 0;
}
/* Does class or module node id reopen a builtin class or module at the top
   level (`class Array`, no superclass), one that exists before any body
   of the program's runs? */
int an_reopens_builtin(const Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (!nt_is_class_or_mod_kind(k) || (k == NK_ClassNode && nt_ref(c->nt, id, "superclass") >= 0)) return 0;
  const char *cn = class_def_key(c, id);
  return cn && !strstr(cn, "__") && (is_builtin_class_name(cn) || is_builtin_module_name(cn)) && !is_object_base_name(cn);
}
/* Does a block in the subtree at root take a parameter of this name, which
   hides the method's own from its body? */
int an_subtree_param_named(const NodeTable *nt, int root, const char *name) {
  if (nt_is_param_kind(nt_kind(nt, root))) {
    const char *pn = nt_str(nt, root, "name");
    if (pn && sp_streq(pn, name)) return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, root); nt_child_next(nt, &it, &ch);) if (an_subtree_param_named(nt, ch, name)) return 1;
  return 0;
}
/* The value of n, the last statement of parentheses `(a; b)` it may be, or -1 for empty ones */
int an_paren_tail(const NodeTable *nt, int n) {
  while (nt_kind(nt, n) == NK_ParenthesesNode) {
    int cnt = 0; const int *st = nt_arr(nt, nt_ref(nt, n, "body"), "body", &cnt);
    if (cnt < 1) return -1;
    n = st[cnt - 1];
  }
  return n;
}
void *an_grow(void *p, int n, int *cap, size_t sz) {
  if (n < *cap) return p;
  *cap = *cap ? *cap * 2 : 16;
  return sp_xrealloc(p, sz * (size_t)*cap);
}
/* Does the program alias method `a` or `b` (NULL for none): an `alias` or an `alias_method` whose old name is one of
   them, or is no literal name (it may be)? The copy an alias makes keeps the method it found.
   The old names are read once per table state (au->al.names, and au->al.open where one is no literal): a call plan asks
   this of several names per definer's call, and a scan of the aliases per ask grew as the aliases times the calls.
   The set holds while the table's count, version and edits but an int field's are the ones it was read at; no int
   field decides an alias's old name. */
int an_aliases_name(Compiler *c, const char *a, const char *b) {
  const NodeTable *nt = c->nt;
  AnUtilCaches *au = an_util_caches(c);
  if (au->al.cnt != nt->count || au->al.ver != nt->version || au->al.edits != nt->edits - nt->int_edits) {
    anh_free(&au->al.names); memset(&au->al.names, 0, sizeof au->al.names);
    au->al.open = 0;
    NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
      const char *o = an_literal_name(nt, nt_ref(nt, id, "old_name"));
      if (!o) au->al.open = 1;
      else if (!anh_has(&au->al.names, o)) anh_add(&au->al.names, o);
    }
    for (int id = an_calls_named_first(c, "alias_method"); id >= 0; id = an_calls_named_next(id)) {
      int n; const int *av = nt_call_args(nt, id, &n);
      const char *o = n >= 2 ? an_literal_name(nt, av[1]) : NULL;
      if (!o) au->al.open = 1;
      else if (!anh_has(&au->al.names, o)) anh_add(&au->al.names, o);
    }
    au->al.cnt = nt->count; au->al.ver = nt->version; au->al.edits = nt->edits - nt->int_edits;
  }
  return au->al.open || (a && anh_has(&au->al.names, a)) || (b && anh_has(&au->al.names, b));
}
int an_name_reached(Compiler *c, const char *name, int except) {
  for (int id = an_calls_named_first(c, name); id >= 0; id = an_calls_named_next(id))
    if (an_written_call(c, id)) return 1;
  return elab_name_spelled(c, name, except, 1);
}

/* Call `call`, renamed onto a helper or put ahead of call `id`, is reported by the name `id` was written with
   (cplan_call_name). */
void an_keep_written_name(NodeTable *nt, int call, int id) {
  const char *wn = nt_str(nt, id, "written_name");
  if (!wn) wn = nt_str(nt, id, "orig_name");
  if (!wn) wn = nt_str(nt, id, "name");
  if (wn && strncmp(wn, "__", 2) != 0) nt_node_set_str(nt, call, "written_name", wn);
}
/* Interposes a call named `name` (with arguments args, -1 for none) between
   call id and its receiver (`r.m` becomes `r.name.m`): a desugar's
   materializing, converting or mapping step. The step is a call on the
   call's receiver, so it takes the private-call permission the call was
   written with (`self.m` becomes `self.name.m`), and the call keeps it: it
   is still the call written on self, the one CRuby checks (`self.to_h { }`
   reaches a private to_h). It takes the call's `&.` too: `r&.m` becomes
   `r&.name&.m`, so a nil receiver answers nil before the step runs, as the
   whole call does in CRuby. Returns the new call, or -1. */
int an_interpose_recv_call(Compiler *c, int id, const char *name, int args) {
  NodeTable *nt = (NodeTable *)c->nt;
  int wrap = nt_new_node(nt, "CallNode");
  if (wrap < 0) return -1;
  nt_node_set_str(nt, wrap, "name", name);
  /* (a helper the program never names: nil answers, or raises for, the call as written) */
  if (strncmp(name, "__enum_to_a", 11) == 0 || strncmp(name, "__to_enum#", 10) == 0) an_keep_written_name(nt, wrap, id);
  nt_node_set_ref(nt, wrap, "receiver", nt_ref(nt, id, "receiver"));
  nt_set_ignore_visibility(nt, wrap, nt_ignore_visibility(nt, id));
  nt_node_set_ref(nt, wrap, "arguments", args);
  nt_node_set_ref(nt, wrap, "block", -1);
  if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, wrap, 1);
  nt_node_set_int(nt, wrap, "recv_hop", 1);   /* (no call of the program's: enum_container_walks) */
  if (nt_int(nt, id, "enum_ahead", 0)) nt_node_set_int(nt, wrap, "enum_ahead", 1);   /* (it runs where the call does) */
  nt_node_set_ref(nt, id, "receiver", wrap);
  /* (reverse_each starts from the end: a String Range with none raises its
     error, not to_a's) */
  if (sp_streq(name, "to_a") && sp_streq(nt_str(nt, id, "name"), "reverse_each")) nt_node_set_int(nt, wrap, "reverse_hop", 1);
  comp_grow_node_arrays(c);
  c->nscope[wrap] = c->nscope[id];
  return wrap;
}

static int an_int_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}
/* The names of the index that `pred` accepts, by their places in it, each name asked once. NULL where more predicates ask
   than are kept. */
typedef struct { int (*pred)(const char *); unsigned gen; int asked, n, cap, *at; } CnAccepted;
static const CnAccepted *cn_accepted(int (*pred)(const char *)) {
  static CnAccepted memo[32];
  CnAccepted *m = memo;
  while (m < memo + 32 && m->pred && m->pred != pred) m++;
  if (m == memo + 32) return NULL;
  if (!m->pred || m->gen != g_cn_names_gen) { m->pred = pred; m->gen = g_cn_names_gen; m->asked = m->n = 0; }
  for (; m->asked < g_cn_names.n; m->asked++) {
    if (!pred(g_cn_names.key[m->asked])) continue;
    SP_VEC_ENSURE(m->at, m->cap, m->n + 1, 32);
    m->at[m->n++] = m->asked;
  }
  return m;
}
/* the calls below n0 of the names `names` lists or `pred` accepts (an
   index of the index's names), ascending and each once */
static int cn_collect(Compiler *c, const char *const *names, int (*pred)(const char *), int n0, int **out) {
  const NodeTable *nt = c->nt;
  an_calls_named_first(c, "");   /* the index of the table as it is */
  int n = 0, cap = 64;
  int *ids = sp_xmalloc(sizeof(int) * (size_t)cap);
  const CnAccepted *ac = names ? NULL : cn_accepted(pred);
  for (int k = 0; names ? names[k] != NULL : k < (ac ? ac->n : g_cn_names.n); k++) {
    int head = -1;
    if (ac) head = g_cn_first[ac->at[k]];
    else if (names) { int j = anh_find(&g_cn_names, names[k]); head = j >= 0 ? g_cn_first[j] : -1; }
    else if (pred(g_cn_names.key[k])) head = g_cn_first[k];
    for (int id = head; id >= 0 && id < n0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      if (n == cap) {
        cap *= 2;
        ids = sp_xrealloc(ids, sizeof(int) * (size_t)cap);
      }
      ids[n++] = id;
    }
  }
  qsort(ids, (size_t)n, sizeof(int), an_int_cmp);
  int m = 0;
  for (int i = 0; i < n; i++) if (m == 0 || ids[m - 1] != ids[i]) ids[m++] = ids[i];
  *out = ids;
  return m;
}
/* The calls whose block is a block argument (`&x`), ascending, rebuilt when
   the table changes as the call names are */
int an_calls_with_block_arg(Compiler *c, int n0, int **out) {
  const NodeTable *nt = c->nt;
  AnUtilCaches *au = an_util_caches(c);
  unsigned long edits = nt->edits - nt->int_edits;
  if (au->ba.ver != nt->version || au->ba.cnt != nt->count || au->ba.edits != edits) {
    au->ba.n = 0;
    int cap = 64;
    free(au->ba.ids);
    au->ba.ids = sp_xmalloc(sizeof(int) * (size_t)cap);
    const int *par = nt_parents((NodeTable *)nt);
    int multi = !par || !nt->par_nref;
    if (!multi) {
      NT_FOREACH_KIND(nt, NK_BlockArgumentNode, ba) {
        if (ba >= nt->par_cap || nt->par_nref[ba] > 1) { multi = 1; break; }
        int id = par[ba];
        if (id >= 0 && nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "block") == ba) {
          if (au->ba.n == cap) {
            cap *= 2;
            au->ba.ids = sp_xrealloc(au->ba.ids, sizeof(int) * (size_t)cap);
          }
          au->ba.ids[au->ba.n++] = id;
        }
      }
      if (!multi && au->ba.n > 1) {
        qsort(au->ba.ids, (size_t)au->ba.n, sizeof(int), an_int_cmp);
        int u = 0;
        for (int i = 0; i < au->ba.n; i++) if (u == 0 || au->ba.ids[u - 1] != au->ba.ids[i]) au->ba.ids[u++] = au->ba.ids[i];
        au->ba.n = u;
      }
    }
    if (multi) {
      au->ba.n = 0;
      for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
        if (nt_call_block_arg(nt, id) < 0) continue;
        if (au->ba.n == cap) {
          cap *= 2;
          au->ba.ids = sp_xrealloc(au->ba.ids, sizeof(int) * (size_t)cap);
        }
        au->ba.ids[au->ba.n++] = id;
      }
    }
    au->ba.ver = nt->version; au->ba.cnt = nt->count; au->ba.edits = edits;
  }
  int m = 0;
  while (m < au->ba.n && au->ba.ids[m] < n0) m++;
  *out = sp_xmalloc(sizeof(int) * (size_t)(m > 0 ? m : 1));
  memcpy(*out, au->ba.ids, sizeof(int) * (size_t)m);
  return m;
}
int an_calls_named_any(Compiler *c, const char *const *names, int n0, int **out) {
  return cn_collect(c, names, NULL, n0, out);
}
int an_calls_named_if(Compiler *c, int (*pred)(const char *), int n0, int **out) {
  return cn_collect(c, NULL, pred, n0, out);
}

/* The LocalVariableWriteNodes of each name, ascending ([0]), and the other
   writes and targets of a local ([1]). Rebuilt when one it holds is renamed or
   retyped (lvw_low_ver); one made since is added. Resolving a Method-typed
   local walked every write of the program per read (method_recv_node), once
   per call site a bound builtin wrapper counts (bam_call_argc). */
static struct {
  ANameHash names;
  int *first[2], *last[2], cap;   /* by name */
  int *next, ncap, cnt;           /* by node */
  const NodeTable *nt;
  unsigned ver;
} g_lw;
static void lw_free(void) {
  anh_free(&g_lw.names);
  for (int q = 0; q < 2; q++) { free(g_lw.first[q]); free(g_lw.last[q]); }
  free(g_lw.next);
  memset(&g_lw, 0, sizeof g_lw);
}
static void lw_sync(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (g_lw.nt != nt || g_lw.ver != nt->lvw_low_ver || nt->lvw_mark != g_lw.cnt || g_lw.cnt > nt->count) lw_free();
  if (g_lw.nt && g_lw.cnt == nt->count) return;
  SP_VEC_ENSURE(g_lw.next, g_lw.ncap, nt->count, 256);
  for (int id = g_lw.cnt; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = nt_is_lvar_write_kind(k) ? nt_str(nt, id, "name") : NULL;
    g_lw.next[id] = -1;
    if (!nm) continue;
    int q = k != NK_LocalVariableWriteNode, h = anh_find(&g_lw.names, nm);
    if (h < 0) {
      anh_add(&g_lw.names, nm); h = g_lw.names.n - 1;
      if (h >= g_lw.cap) {
        g_lw.cap = g_lw.cap ? g_lw.cap * 2 : 64;
        for (int s = 0; s < 2; s++) {
          g_lw.first[s] = sp_xrealloc(g_lw.first[s], sizeof(int) * (size_t)g_lw.cap);
          g_lw.last[s] = sp_xrealloc(g_lw.last[s], sizeof(int) * (size_t)g_lw.cap);
        }
      }
      for (int s = 0; s < 2; s++) g_lw.first[s][h] = g_lw.last[s][h] = -1;
    }
    if (g_lw.last[q][h] >= 0) g_lw.next[g_lw.last[q][h]] = id;
    else g_lw.first[q][h] = id;
    g_lw.last[q][h] = id;
  }
  g_lw.nt = nt; g_lw.ver = nt->lvw_low_ver; g_lw.cnt = nt->lvw_mark = nt->count;
}
static int lw_first(Compiler *c, int other, const char *name) {
  if (!name) return -1;
  lw_sync(c);
  int k = anh_find(&g_lw.names, name);
  return k >= 0 ? g_lw.first[other][k] : -1;
}
int an_local_writes_named_first(Compiler *c, const char *name) { return lw_first(c, 0, name); }
int an_local_writes_named_next(int id) { return (id >= 0 && id < g_lw.cnt) ? g_lw.next[id] : -1; }
/* See analyze_internal.h. */
int an_local_stores_first(Compiler *c, const char *name) {
  int w = lw_first(c, 0, name), o = lw_first(c, 1, name);
  return w >= 0 ? w : o;
}
int an_local_stores_next(Compiler *c, const char *name, int id) {
  if (nt_kind(c->nt, id) != NK_LocalVariableWriteNode) return g_lw.next[id];
  int w = g_lw.next[id];
  return w >= 0 ? w : lw_first(c, 1, name);
}
int an_place_under(Compiler *c, int n, int root) {
  const NodeTable *nt = c->nt;
  const int *par = nt_parents((NodeTable *)nt);
  for (int p = n; p >= 0; p = par[p]) {
    if (nt->par_nref[p] > 1) return -1;
    if (p == root) return 1;
    if (p != n && nt_is_scope_owner_kind(nt_kind(nt, p))) return 0;
  }
  return 0;
}

/* str_in is defined in types.c. */
/* recv is `singleton_class` or `self.singleton_class`, with no arguments and
   no block: in a class or module body, the body's own singleton class, on
   which `singleton_class.attr_reader :x` defines what `class << self;
   attr_reader :x; end` does */
int nt_self_singleton_class(const NodeTable *nt, int recv) {
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || !nt_name_is(nt, recv, SYM_SINGLETON_CLASS) ||
      nt_ref(nt, recv, "arguments") >= 0 || nt_ref(nt, recv, "block") >= 0) return 0;
  int r = nt_ref(nt, recv, "receiver");
  return r < 0 || nt_kind(nt, r) == NK_SelfNode;
}

/* A construct whose VALUE is an empty container. Its type reads UNKNOWN
   because it carries no element type, which is not the same as producing no
   value -- and the two were conflated wherever an expression's type decides
   whether to keep its result. In a `rescue` that meant the array was built
   and thrown away (`x = ([] rescue 0)` assigned nil), and in a begin/rescue
   the value unified to the handler's Integer and the array pointer went into
   an sp_int slot (#3495, #3496). An `Array.new` or `Hash.new` the program
   answers with its own class method is that method's value, not an empty
   container. */
int node_is_empty_container(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  node = nt_paren_single(nt, node);   /* `([])` is as empty as `[]` */
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_ArrayNode || k == NK_HashNode || k == NK_KeywordHashNode) {
    int n = 0;
    nt_arr(nt, node, "elements", &n);
    return n == 0;
  }
  return k == NK_CallNode && an_bare_empty_container(c, node);
}

/* If `node` (through parentheses) is a plain zero-argument, blockless
   `.freeze` / `.dup` / `.clone` / `.itself` on an empty container (`[]`, `{}`, bare
   `Array.new` / `Hash.new`) with no user override replacing the builtin,
   return the unwrapped receiver node and set *frozen_out (when non-NULL) to 1
   for `freeze` and 0 otherwise; else return -1. */
int empty_container_copy_recv(Compiler *c, int node, int *frozen_out) {
  const NodeTable *nt = c->nt;
  int u = nt_paren_single(nt, node);
  if (u < 0 || nt_kind(nt, u) != NK_CallNode || nt_ref(nt, u, "block") >= 0) return -1;
  int recv = nt_ref(nt, u, "receiver");
  if (recv < 0) return -1;
  const char *nm = nt_str(nt, u, "name");
  int args = nt_ref(nt, u, "arguments"), an = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &an);
  if (an != 0 || !nm || !is_self_copy(nm)) return -1;
  CallPlan cp = cplan_user(c, u);
  if (cp.mi >= 0 || cp.dispatch != CP_NONE) return -1;
  int r = nt_paren_single(nt, recv);
  if (!node_is_empty_container(c, r)) return -1;
  if (frozen_out) *frozen_out = sp_streq(nm, "freeze");
  return r;
}

int is_arith_op(const char *op) {
  static const char *const set[] = {"+", "-", "*", "/", "%", "**", NULL};
  return str_in(op, set);
}
int is_cmp_op(const char *op) {
  static const char *const set[] = {"<", ">", "<=", ">=", NULL};
  return str_in(op, set);
}
/* The numeric operations CRuby routes through #coerce: the arithmetic
   operators, Integer's bitwise &, | and ^, the ordered comparisons and
   `<=>`, and the named division family.
   `==` is deliberately absent -- Numeric#== answers false for an operand it
   cannot coerce rather than asking, so routing it here would turn a plain
   false into the coerced comparison. */
int is_numeric_coerce_op(const char *op) {
  static const char *const set[] = {
    "+", "-", "*", "/", "%", "**", "&", "|", "^",
    "<", ">", "<=", ">=", "<=>",
    "div", "modulo", "remainder", "quo", "fdiv", "divmod", NULL};
  return str_in(op, set);
}
/* A named division (or Integer#pow) of a number by a boxed operand, which may
   be an object with #coerce where the program defines one: the runtime entry
   asks it, and the answer is the pair's. */
int numeric_coerce_boxed_op(Compiler *c, const char *op, TyKind rt, TyKind at) {
  static const char *const set[] = { "div", "divmod", "quo", "fdiv", NULL };
  if (at != TY_POLY || !op) return 0;
  if (is_cmp_op(op)) return an_user_defines_method(c, "coerce") && an_user_defines_method(c, op);
  if (!str_in(op, set) && !(sp_streq(op, "pow") && (rt == TY_INT || rt == TY_BIGINT))) return 0;
  return an_user_defines_method(c, "coerce");
}
/* 1 if class k defines a #coerce whose SHAPE the protocol can use: one
   that a call passing the other operand binds (conv_takes_one_arg). Nothing
   here consults reachability or the return type, because compute_reachable runs long after the type fixpoint -- a predicate
   that asked would answer 0 for every call the fixpoint makes and the rule
   would be dormant exactly where it is needed. Typing and emission both ask
   this, so they agree at every point in the pipeline; whether the coerce
   dispatch ends up carrying an arm for the class is a separate question that
   only codegen needs (class_coerce_emittable), and a class that fails it finds
   the hook unhandled and gets the TypeError CRuby raises for it anyway. The
   plan answers it at the call id that coerces its operand op (id -1: the
   dispatcher's, whose table switch no call stands behind). */
int class_has_coerce_shape(Compiler *c, int site, int op, int k) {
  int mi = cplan_implied_target(c, site, op, k, "coerce", 0, NULL);
  if (mi < 0) return 0;
  return conv_takes_one_arg(c, mi);
}
/* 1 if class k defines a #coerce this TU emits and can call from the runtime
   hook with the other operand (conv_takes_one_arg). The coerce protocol
   needs it for `5 + obj` where obj only reads poly. The return type is not asked: a #coerce that
   answers something other than the [other, self] pair gets an arm all the
   same, and the dispatch raises CRuby's "coerce must return [x, y]" for it.
   Without the arm the hook was unhandled, and `4.2 <=> obj` answered nil
   where CRuby raises. */
int class_coerce_emittable(Compiler *c, int k) {
  int mi = cplan_hook_entry(c, k, "coerce", 1);
  if (mi < 0) mi = call_target(c, -1, k, "coerce", CT_METHODS | CT_SHARED, NULL);
  if (mi < 0) return 0;
  Scope *m = &c->scopes[mi];
  /* (one that hands its block on is called with none, through its clone) */
  if (!m->reachable || scope_unspliced_fn(c, mi) < 0 || scope_is_shadowed(c, mi) || m->is_transplanted_source)
    return 0;
  return conv_takes_one_arg(c, mi);
}
/* Typed String comparison accepts a zero-parameter #to_str returning a
   String or a boxed value. Inference and the direct comparison emitter
   share this predicate. Boxed comparisons use the runtime conversion hook.
   Only classes compiled in this translation unit can supply a direct call. */
int class_has_to_str_shape(Compiler *c, int site, int op, int k) {
  if (k < 0 || k >= c->nclasses || c->classes[k].is_native_class) return 0;
  int mi = cplan_implied_target(c, site, op, k, "to_str", 0, NULL);
  /* (none on the chain: the roots', which the boxed object's bridge calls) */
  if (mi < 0) return cplan_conv_root_method(c, site, k, "to_str") >= 0 || cplan_conv_mm_helper(c, k, "to_str").mi >= 0;
  Scope *m = &c->scopes[mi];
  /* Reachability seeds implicit protocols by the method's own name. An
     alias to a differently named body does not establish that body here. */
  if (!sp_streq(m->name, "to_str")) return 0;
  /* (its parameters all taking their defaults, which emit_conv_call fills) */
  return conv_takes_no_args(c, mi) && (m->ret == TY_STRING || m->ret == TY_POLY);
}
int is_eq_op(const char *op) {
  static const char *const set[] = {"==", "!=", "===", NULL};
  return str_in(op, set);
}
/* 1 for a local-write kind whose `value` is what the local then holds (a
   plain write, or `||=`/`&&=`, which bind it or keep the old one); 0 for a
   multiple-assignment, for, rescue or pattern target and for `op=`. */
int local_write_binds_value(NodeKind k) {
  return k == NK_LocalVariableWriteNode || k == NK_LocalVariableOrWriteNode ||
         k == NK_LocalVariableAndWriteNode;
}
/* A local variable that statically holds exactly one user class (every write
   in its scope assigns the same class constant) resolves to that class index;
   -1 when dynamic. Lets `k = Klass; k.new(...)` and `k.members` dispatch
   statically. */
/* (the locals whose writes are being read, outermost first: a write that copies one of them, `k = k` or `t = k; k =
   t`, holds a class the other writes already name, and adds none; -2 where only such writes are found) */
static int cvs_ci(Compiler *c, int node, const char **held, int nheld);
int class_var_static_ci(Compiler *c, int node) {
  int ci = cvs_ci(c, node, NULL, 0);
  return ci < 0 ? -1 : ci;
}
static int cvs_ci(Compiler *c, int node, const char **held, int nheld) {
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, node);
  /* an inline `Struct.new(...)` / `Data.define(...)` receiver resolves to the
     anon class synthesized for that call node (#2682) */
  if (ty_k == NK_CallNode && class_def_is_record_call(nt, node))
    return anon_struct_ci_for_value(c, node);
  if (ty_k != NK_LocalVariableReadNode) return -1;
  const char *vn = nt_str(nt, node, "name");
  if (!vn) return -1;
  Scope *sc = comp_scope_of(c, node);
  int found = -2;
  const char *in[10];
  for (int i = 0; i < nheld; i++) in[i] = held[i];
  in[nheld] = vn;
  /* the (scope, name) chain: the name-keyed one degenerates on machine-
     generated programs, where one local name recurs in thousands of scopes */
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    /* a multiple-assignment, for, rescue or pattern target, or an op-write,
       binds a value no constant names; `||=`/`&&=` bind theirs or keep one */
    if (!local_write_binds_value(nt_kind(nt, w))) return -1;
    int val = nt_ref(nt, w, "value");
    NodeKind vk = nt_kind(nt, val);
    /* a constant, or a path to one by its leaf (`k = Outer::Foo`), as
       class_recv_static_ci reads a receiver */
    int ci = (nt_is_const_ref_kind(vk))
             ? const_node_class_index(c, val) : -1;
    /* k = Struct.new(:a, :b): resolve to the anonymous struct class the walk
       made at this write (keyed by def_node) */
    if (ci < 0 && class_def_is_record_call(nt, val)) {
      for (int k = comp_class_of_def(c, w); k >= 0; k = comp_class_def_next(c, k))
        if (c->classes[k].is_anon_struct) { ci = k; break; }
    }
    /* `i = k`, another local of the scope that holds one class, holds it
       too (a bounded chain) */
    if (ci < 0 && vk == NK_LocalVariableReadNode && nt_str(nt, val, "name") && comp_scope_of(c, val) == sc) {
      const char *rn = nt_str(nt, val, "name");
      int copy = 0;
      for (int i = 0; i <= nheld && !copy; i++) copy = sp_streq(in[i], rn);
      if (copy) continue;
      if (nheld + 1 < 9) ci = cvs_ci(c, val, in, nheld + 1);
      if (ci == -2) continue;
    }
    if (ci < 0) return -1;                   /* a non-class write: dynamic */
    if (found >= 0 && found != ci) return -1; /* two classes: dynamic */
    found = ci;
  }
  return found;
}
/* The builtin class or module a local read holds at compile time: every
   write of the local in its scope assigns the same builtin by its constant
   (`x = Float`), its name; NULL where a write may hold anything else. */
const char *local_static_builtin(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_kind(nt, node) == NK_LocalVariableReadNode ? nt_str(nt, node, "name") : NULL;
  if (!vn) return NULL;
  Scope *sc = comp_scope_of(c, node);
  if (!sc) return NULL;
  const char *found = NULL;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) return NULL;
    int val = nt_ref(nt, w, "value");
    if (val < 0 || nt_kind(nt, val) != NK_ConstantReadNode || const_node_class_index(c, val) >= 0) return NULL;
    const char *bn = const_node_builtin_name(c, val);
    if (!bn) bn = nt_str(nt, val, "name");
    if (!bn || !(is_builtin_class_name(bn) || is_builtin_module_name(bn))) return NULL;
    if (found && !sp_streq(found, bn)) return NULL;
    found = bn;
  }
  return found;
}
/* The user class a class-valued receiver names at compile time: a constant
   (`Foo`, or the leaf of `Outer::Foo`) or a local that holds one class;
   -1 when it is only known at run time. */
int class_recv_static_ci(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if ((nt_is_const_ref_kind(k)) &&
      key_name(c, node))
    return const_node_class_index(c, node);
  if (k == NK_SelfNode) {
    int iec = ie_class_eval_target(c, node);
    if (iec >= 0) return iec;
    return class_body_self_ci(c, node);
  }
  return class_var_static_ci(c, node);
}
/* Is class a class b or one above or below it, by the parent chain as
   written (an ivar of one is an ivar of the other's instances)? */
static int civ_related(Compiler *c, int a, int b) {
  for (int x = a; x >= 0; x = c->classes[x].parent) if (x == b) return 1;
  for (int x = b; x >= 0; x = c->classes[x].parent) if (x == a) return 1;
  return 0;
}
/* The program class an ivar read in an instance method holds, as
   class_var_static_ci reads a local: every store to the ivar in an
   instance method of its class, or of a class above or below it, is a
   plain write (or `||=`, `&&=`) of the same class constant, and no
   attribute writer, top-level or module method, or literal-named
   instance_variable_set stores it. -1 otherwise. A slot no write has
   reached yet is nil, and a store these do not see (a computed name, an
   instance_eval block) may put another class there: only the run time
   tells, and the Method's maker tests it (emit_method_obj_target). */
static int class_ivar_static_ci_raw(Compiler *c, int node);
int class_ivar_static_ci(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count || nt_kind(nt, node) != NK_InstanceVariableReadNode) return -1;
  /* the scan reads the whole program: once per read while the tree and
     the class table stay as they are (the answer + 2; 0 not asked) */
  static int *memo; static int memo_cap, memo_ncls; static unsigned memo_ver;
  if (nt->version != memo_ver || c->nclasses != memo_ncls || nt->count > memo_cap) {
    if (nt->count > memo_cap) {
      memo_cap = nt->count * 2;
      free(memo);
      memo = sp_xmalloc(sizeof *memo * (size_t)memo_cap);
    }
    memset(memo, 0, sizeof *memo * (size_t)memo_cap);
    memo_ver = nt->version; memo_ncls = c->nclasses;
  }
  if (!memo[node]) memo[node] = class_ivar_static_ci_raw(c, node) + 2;
  return memo[node] - 2;
}
static int class_ivar_static_ci_raw(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, node, "name");
  Scope *sc = vn ? comp_scope_of(c, node) : NULL;
  int own = sc && !sc->is_cmethod ? sc->class_id : -1;
  if (own < 0 || own == c->toplevel_class || comp_class_is_module(c, &c->classes[own])) return -1;
  for (int k = 0; k < c->nclasses; k++)
    if (comp_is_writer(&c->classes[k], vn + 1) && civ_related(c, k, own)) return -1;
  static const NodeKind stores[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
                                     NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode,
                                     NK_InstanceVariableTargetNode };
  int found = -1;
  for (size_t s = 0; s < sizeof stores / sizeof stores[0]; s++)
    for (int w = comp_kind_first(c, stores[s]); w >= 0; w = comp_kind_next(c, w)) {
      const char *wn = nt_str(nt, w, "name");
      Scope *ws = wn && sp_streq(wn, vn) ? comp_scope_of(c, w) : NULL;
      /* (a class body's or a class method's store is the class's own ivar,
         and the top level's main's) */
      if (!ws || !ws->name || ws->is_cmethod) continue;
      int k = ws->class_id;
      if (k < 0 || k == c->toplevel_class || comp_class_is_module(c, &c->classes[k])) return -1;
      if (!civ_related(c, k, own)) continue;
      int val = nt_ref(nt, w, "value");
      NodeKind vk = val >= 0 ? nt_kind(nt, val) : NK_NONE;
      int ci = stores[s] != NK_InstanceVariableOperatorWriteNode && stores[s] != NK_InstanceVariableTargetNode &&
               (nt_is_const_ref_kind(vk)) ? const_node_class_index(c, val) : -1;
      if (ci < 0 || is_builtin_reopen(c->classes[ci].name) || (found >= 0 && found != ci)) return -1;
      found = ci;
    }
  if (found < 0) return -1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y)
    if (nt_str(nt, y, "value") && sp_streq(nt_str(nt, y, "value"), vn)) return -1;
  NT_FOREACH_KIND(nt, NK_StringNode, y)
    if (nt_str(nt, y, "content") && sp_streq(nt_str(nt, y, "content"), vn)) return -1;
  return found;
}
/* The class or module `self` is at node: the one whose body holds it,
   outside a method (self_class_body), as `self.m` there reaches it; -1 in a
   `class << X` body (self is X's singleton class) or a block whose self
   instance_eval or instance_exec rebinds. */
int class_body_self_ci(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_SelfNode) return -1;
  if (nt_pass_flag(nt, node, NT_PF_SCLASS_VALUE) || nt_int(nt, node, "ie_rself", 0)) return -1;
  int iec = ie_class_eval_target(c, node);
  if (iec >= 0 && iec < c->nclasses && c->classes[iec].name) return iec;
  if (nt_pass_flag(nt, node, NT_PF_IE_SELF)) return -1;
  int k = self_class_body(c, node);
  return k >= 0 && k < c->nclasses && c->classes[k].name ? k : -1;
}
/* See compiler.h. */
int class_body_self_cmethod(Compiler *c, int id, int recv, const char *name) {
  int k = is_new_name(name) ? -1 : class_body_self_ci(c, recv);
  return k >= 0 ? cplan_cmethod_target(c, id, k, name, 0) : -1;
}

/* See compiler.h. */
int record_recv_class(Compiler *c, int node) {
  int ci = -1;
  if (nt_kind(c->nt, node) == NK_SelfNode) {
    const Scope *s = comp_scope_of(c, node);
    /* a self instance_eval or instance_exec rebinds is the receiver it is
       handed, not the class of the method around it: that receiver's own
       dispatch answers, at run time for a proc (ie_rself) */
    if (nt_int(c->nt, node, "ie_rself", 0) || ie_class_of(c, node) != -1) return -1;
    if (s && s->is_cmethod) ci = s->class_id;
    else ci = class_body_self_ci(c, node);   /* a class body's self, a Struct.new block's among them */
  }
  else ci = class_recv_static_ci(c, node);
  return ci >= 0 && c->classes[ci].is_struct ? ci : -1;
}

/* Does constant write w (a write the load record holds, LR_WRITE, or one
   const_writes_head lists) give the constant a value the program computes
   (`K = mk`), rather than define one of the program's classes: a class or
   module header, `K = Class.new`, `K = Struct.new(...)` or `Data.define`?
   Such a write can hold any value, a class among them. */
static int const_write_holds_value(const NodeTable *nt, int w) {
  NodeKind k = w >= 0 ? nt_kind(nt, w) : NK_NONE;
  return k != NK_NONE && k != NK_ClassNode && k != NK_ModuleNode && class_def_builder(nt, w) < 0 &&
         class_def_record(nt, w) < 0;
}

/* See compiler.h. */
int const_writes_hold_value(Compiler *c, const char *key) {
  for (int w = const_writes_head(c, key); w >= 0; w = const_writes_next(c, w))
    if (const_write_holds_value(c->nt, w)) return 1;
  return 0;
}

/* A constant that may hold a class known only at run time, judged on its
   writes alone: lexical lookup finds a visible write of a value
   (const_write_holds_value), and the constant is not a class named by the
   program, a builtin class or an alias, which have their own static
   dispatch. It reads no type, so the census ahead of the type fixpoint
   can ask it (cplan_cv_ctor_shape); const_class_value_only adds the slot's
   type. */
int const_writes_may_hold_class(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  const char *nm = nt_is_const_ref_kind(k) ? const_key_at(c, node) : NULL;
  if (!nm || class_recv_static_ci(c, node) >= 0 || is_builtin_class_name(nm) || resolve_class_alias_chain(c, nm)) return 0;
  /* the record knows the constant by the leaf the program wrote: a slot key
     the record gave a value constant whose leaf another constant also
     names (`B::Context` beside a class A::Context, keyed B__Context) is no
     name it holds */
  const char *leaf = const_key_differs(c, node) && nt_str(nt, node, "name") ? nt_str(nt, node, "name") : nm;
  const LrDef *d = NULL;
  if (k == NK_ConstantReadNode)
    return elab_const_at(c, node, leaf, (LoadPoint){ -1, -1, -1 }, &d) != ELAB_NO && d && d->kind == LR_WRITE &&
           const_write_holds_value(nt, d->node);
  /* `M::X` (or `::X`): the write must be the constant of the class or
     module the parent names (Object's for `::X`) where the read stands, as
     `M::X` looks it up; a parent known only at run time names none */
  int par = nt_ref(nt, node, "parent");
  int owner = par < 0 ? -1 : class_recv_static_ci(c, par);
  if (par >= 0 && owner < 0) return 0;
  return elab_const_own_at(c, owner, leaf, elab_point_of(c, node), &d) != ELAB_NO && d && d->kind == LR_WRITE &&
         const_write_holds_value(nt, d->node);
}

/* A constant slot whose value may be a class known only at run time: one
   const_writes_may_hold_class takes whose slot is typed Class or poly. A
   Class slot dispatches on that class, and a poly slot on its tag and
   class. A conditional or deferred write can replace the class with
   another value; the slot's joined type includes both. */
int const_class_value_only(Compiler *c, int node) {
  if (!const_writes_may_hold_class(c, node)) return 0;
  LocalVar *lv = comp_const(c, const_key_at(c, node));
  return lv && (lv->type == TY_CLASS || lv->type == TY_POLY);
}

/* The class method `name` the program defines for the class a class-valued
   receiver names at compile time (class_recv_static_ci), up its ancestors;
   -1 when there is none or the class is known only at run time: the target
   of call `call` on receiver `node` (call_target). */
/* Does the program answer Module#name / to_s / inspect (nm) for every class
   value, outside any one class's own chain: an instance method of a reopened
   Module or Class (or a module they include), or a class method of Object or
   BasicObject, which every class inherits? Then the builtin reader, and its
   arity, is not what a call reaches. */
static int prog_owns_class_name_reader(Compiler *c, int id, const char *nm) {
  int k;
  if ((k = comp_core_class(c, CORE_MODULE)) >= 0 && call_target(c, id, k, nm, CT_METHODS, NULL) >= 0) return 1;
  if ((k = comp_core_class(c, CORE_CLASS)) >= 0 && call_target(c, id, k, nm, CT_METHODS, NULL) >= 0) return 1;
  if ((k = comp_core_class(c, CORE_OBJECT)) >= 0 && call_target(c, id, k, nm, CT_CMETHOD, NULL) >= 0) return 1;
  if ((k = comp_core_class(c, CORE_BASIC_OBJECT)) >= 0 && call_target(c, id, k, nm, CT_CMETHOD, NULL) >= 0) return 1;
  return 0;
}
/* ...and do these arguments give Module#name / to_s / inspect a count the
   compiler knows, so the call raises the arity ArgumentError: one or more
   arguments, no splat and no `**h` (only the run time knows those), and
   no program method answering the reader for every class? */
int class_name_reader_argc_raises(Compiler *c, int id, const char *nm, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  if (argc <= 0 || nt_argv_has_splat(nt, argv, argc) || prog_owns_class_name_reader(c, id, nm)) return 0;
  for (int i = 0; i < argc; i++) {
    if (nt_kind(nt, argv[i]) != NK_KeywordHashNode) continue;
    int en = 0; const int *el = nt_arr(nt, argv[i], "elements", &en);
    for (int e = 0; e < en; e++) if (nt_kind(nt, el[e]) != NK_AssocNode) return 0;
  }
  return 1;
}
int class_recv_user_cmethod(Compiler *c, int call, int node, const char *name) {
  int ci = class_recv_static_ci(c, node);
  return ci >= 0 ? call_target(c, call, ci, name, CT_CMETHOD, NULL) : -1;
}

int class_self_user_cmethod(Compiler *c, int call, int node, const char *name) {
  int mi = class_recv_user_cmethod(c, call, node, name);
  if (mi >= 0 || cplan_builtin_call(c, call) || (node >= 0 && nt_kind(c->nt, node) != NK_SelfNode)) return mi;
  const Scope *s = comp_scope_of(c, call);
  return s && s->is_cmethod && s->class_id >= 0 ? call_target(c, call, s->class_id, name, CT_CMETHOD, NULL) : -1;
}

/* See the header. */
int class_relatives_own(Compiler *c, int call, int node, const char *name) {
  static const char *const names[] = { "superclass", "ancestors", "subclasses", "included_modules" };
  int asked = 0, n = 0;
  for (int i = 0; i < 4 && !asked; i++) asked = sp_streq(name, names[i]);
  if (!asked || cplan_builtin_call(c, call)) return 0;
  if (class_recv_static_ci(c, node) >= 0) return class_recv_user_cmethod(c, call, node, name) >= 0;
  if (!class_recv_is_dynamic(c, node)) return 0;
  comp_cmethod_candidates(c, name, &n);
  return n > 0;
}

/* A static method name is consumed as a C string. Leave symbols with
   embedded NULs to runtime dispatch, which has the full byte length. */
static const char *static_symbol_name(const NodeTable *nt, int id) {
  const char *name = nt_str(nt, id, "value");
  return name && strlen(name) == nt_str_len(nt, id, "value") ? name : NULL;
}

/* The literal symbol behind a symbol-typed expression: a SymbolNode itself,
   or a local variable whose only write (in its scope, plain write) is one.
   Lets inject(:op)-style operator selection see through `s = :+; a.inject(s)`.
   Returns the symbol's name, or NULL. */
const char *sym_static_value(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0) return NULL;
  NodeKind ty_k = nt_kind(nt, node);
  if (ty_k == NK_SymbolNode) return static_symbol_name(nt, node);
  if (ty_k != NK_LocalVariableReadNode) return NULL;
  const char *vn = nt_str(nt, node, "name");
  if (!vn) return NULL;
  Scope *sc = comp_scope_of(c, node);
  int val = -1;
  for (int w = 0; w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    if (!nt_is_lvar_write_kind(k))
      continue;
    const char *wn = nt_str(nt, w, "name");
    /* another scope's local of the name is another variable */
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    if (k != NK_LocalVariableWriteNode || val >= 0)
      return NULL;
    val = nt_ref(nt, w, "value");
  }
  if (val < 0) return NULL;
  NodeKind vk = nt_kind(nt, val);
  return (vk == NK_SymbolNode) ? static_symbol_name(nt, val) : NULL;
}

/* A CallNode chain that evaluates to a Lazy (a `.lazy` somewhere in the
   receiver spine, and a lazy-producing transform -- not a forcing terminal --
   on top). Such a value has no runtime representation in spinel; it is only
   ever fused at a forcing site. (#2932) */
/* See compiler.h for the masks. Every name carries SP_MUT_LOCAL; the
   narrower sites drop the mutators their storage shape cannot serve:
     append_as_bytes            has no guard-narrowed re-route arm
   `[]=` insert slice! setbyte reach an ivar, and a reader call handing out
   its handle, through the shared-mutable shim's shadow (#4363), and a
   guard-narrowed box through its poly arm as the others do. */
int sp_str_mutator(const char *nm, unsigned want) {
  /* This byte-mutator API excludes state-only names. */
  return bop_name_mutates(nm, want ? want : BOP_MUT_LOCAL);
}
/* A String call whose value is its receiver, whatever it did to it first:
   to_s, to_str, itself and freeze, and the mutators that answer self --
   prepend, insert, replace, clear, reverse!, force_encoding, encode!. (`<<`
   and concat, which every String alias walk already takes, are left to
   those walks.) A block would make the name some other method's. Whether
   the receiver IS a String is the caller's question: to_s and itself are
   every class's names. */
int str_self_call(const NodeTable *nt, int id) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  if (nt_ref(nt, id, "receiver") < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  if (nt_argv_has(nt, av, ac, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) return 0;
  if (ac == 0 && (sp_streq(nm, "to_s") || sp_streq(nm, "to_str") || sp_streq(nm, "itself") ||
                  sp_streq(nm, "freeze") || sp_streq(nm, "clear") || sp_streq(nm, "reverse!")))
    return 1;
  if (ac == 1 && (sp_streq(nm, "replace") || sp_streq(nm, "force_encoding") ||
                  sp_streq(nm, "encode!") || sp_streq(nm, "prepend")))
    return 1;
  return ac == 2 && sp_streq(nm, "insert");
}
int fiber_storage_recv(const Compiler *c, const NodeTable *nt, int recv) {
  NodeKind rk = nt_kind(nt, recv);
  const char *rn = key_name(c, recv);
  if (rk == NK_ConstantReadNode) return rn && sp_streq(rn, "Fiber");
  if (rk != NK_CallNode) return 0;
  int rr = nt_ref(nt, recv, "receiver");
  if (!rn || !sp_streq(rn, "current") || rr < 0) return 0;
  NodeKind rrk = nt_kind(nt, rr);
  const char *rrn = nt_str(nt, rr, "name");
  return rrk == NK_ConstantReadNode && rrn && sp_streq(rrn, "Fiber");
}
/* A receiver-mutating Array method. */
int array_mutator_name(const char *nm) {
  size_t l = nm ? strlen(nm) : 0;
  if (!l) return 0;
  static const char *const M[] = {
    "<<", "push", "append", "unshift", "prepend", "insert", "concat", "fill",
    "clear", "delete", "delete_at", "pop", "shift", "replace", "[]=", "keep_if",
    "delete_if", "slice!", NULL };
  for (int i = 0; M[i]; i++) if (sp_streq(nm, M[i])) return 1;
  return nm[l - 1] == '!';
}

int lazy_stage_name(const char *nm) {
  static const char *const ST[] = {
    /* re-lazy on an already-lazy chain is transparent */
    "lazy",
    /* block stages (LAZY_BLOCK_STAGE in codegen_call.c) */
    "map", "collect", "select", "filter", "find_all", "reject",
    "take_while", "drop_while", "filter_map", "flat_map", "collect_concat",
    /* blockless counter / grouping stages (LAZY_COUNTER_STAGE) */
    "take", "drop", "each_slice", "each_cons",
    /* value stages the pipeline fuses (OP_COMPACT, OP_UNIQ, OP_ZIP) */
    "compact", "uniq", "zip", NULL };
  if (!nm) return 0;
  return str_in(nm, ST);
}

static int chain_is_lazy_valued_1(Compiler *c, int node);
/* Does a class of the program define a `lazy` that call may reach: then the call's value is whatever that method
   answers, which no Enumerator::Lazy is known to be (a user's `def lazy = @memo ||= {}`) */
static int lazy_name_is_programs(Compiler *c, int call) {
  int any = 0;
  for (int ci = 0; ci < c->nclasses && !any; ci++)
    if (call_target(c, call, ci, "lazy", CT_OWN, NULL) >= 0) any = 1;
  if (!any) return 0;
  /* (a receiver of one class: whether its own lookup reaches the program's; any other receiver may be one) */
  int recv = nt_ref(c->nt, call, "receiver");
  if (cplan_builtin_call(c, call)) return 0;
  TyKind t = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    return cid < 0 || cid >= c->nclasses || call_target(c, call, cid, "lazy", 0, NULL) >= 0;
  }
  if (ty_is_array(t) || ty_is_hash(t) || t == TY_RANGE) {
    /* (a builtin's lazy, unless the program reopens that builtin with its own) */
    const char *bn = ty_is_array(t) ? "Array" : ty_is_hash(t) ? "Hash" : "Range";
    int bc = comp_builtin_class_named(c, bn);
    return bc >= 0 && bc < c->nclasses && call_target(c, call, bc, "lazy", 0, NULL) >= 0;
  }
  /* (a boxed receiver may be one of the program's, where the program makes one, or one taking the lazy of a module
     the builtins give, Enumerable's; one not typed yet is asked again once it is) */
  return t == TY_POLY && (!an_user_recv_defines_method(c, "lazy") || an_lazy_user_live(c));
}
/* lazy_alias_chain resolves an alias by calling back in here, so the hop bound
   inside has to span the RECURSION and not just one call's own walk: on a
   self-referential write (`s = s.take(n)`) the two alternate, every new frame
   started the counter again, and the compiler ran out of stack. #3324 bounded
   the walk; this bounds the mutual recursion (#3929). */
int chain_is_lazy_valued(Compiler *c, int node) {
  static int depth = 0;
  int r;
  if (depth > 8) return 0;
  depth++;
  r = chain_is_lazy_valued_1(c, node);
  depth--;
  return r;
}
static int chain_is_lazy_valued_1(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return 0;
  const char *top = nt_str(nt, node, "name");
  if (!top) return 0;
  /* with_index / zip keep the VALUE lazy (so a chain ending in them is still
     a Lazy for recognition purposes) but the pipeline cannot fuse them, so
     they are not stages -- the write-suppression walk must not accept them. */
  if (!lazy_stage_name(top) && !sp_streq(top, "with_index") &&
      !sp_streq(top, "each_with_index") && !sp_streq(top, "zip"))
    return 0;
  int hops = 0;
  for (int cur = node; cur >= 0; ) {
    /* part of the chain may be held in a variable
       (`s = src.lazy.select{}; s.each_cons(2).lazy...`): resolve the
       single-plain-write alias and keep walking. Bounded: a
       self-referential write (`s = s.map{}`) would otherwise recurse
       through lazy_alias_chain forever (#3324). */
    if (nt_kind(nt, cur) == NK_LocalVariableReadNode) {
      if (++hops > 8) return 0;
      int a = lazy_alias_chain(c, cur);
      if (a < 0) return 0;
      cur = a;
      continue;
    }
    if (nt_kind(nt, cur) != NK_CallNode) return 0;
    const char *nm = nt_str(nt, cur, "name");
    /* (Enumerable#lazy takes no argument, and a class or module value answers none of its own: `M.lazy(1)` is
       the call's own NoMethodError or ArgumentError, no chain) */
    if (nm && sp_streq(nm, "lazy") && nt_ref(nt, cur, "block") < 0) {
      int lr = nt_ref(nt, cur, "receiver");
      if (nt_ref(nt, cur, "arguments") >= 0 || (lr >= 0 && infer_type(c, lr) == TY_CLASS)) return 0;
      return !lazy_name_is_programs(c, cur);
    }
    cur = nt_ref(nt, cur, "receiver");
  }
  return 0;
}

/* A rewrite can leave several references to a node. Keep the first
   direct consumer in table order in that case. Use the live parent
   index when unambiguous, without refreshing a caller's borrowed map. */
int an_lazy_next_call(const NodeTable *nt, int node) {
  if (node < 0 || node >= nt->count) return -1;
  if (nt->par && node < nt->par_cap && nt->par_nref[node] <= 1) {
    int p = nt->par[node];
    return p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == node ? p : -1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k)
    if (nt_ref(nt, k, "receiver") == node) return k;
  return -1;
}

/* A constant whose value is a lazy chain has no slot, and a read of it is one of no constant */
int lazy_constant_written(Compiler *c, const char *name) {
  static const NodeKind writes[] = { NK_ConstantWriteNode, NK_ConstantPathWriteNode, NK_ConstantOrWriteNode, NK_ConstantPathOrWriteNode };
  const NodeTable *nt = c->nt;
  if (!name || an_calls_named_first(c, "lazy") < 0) return 0;
  for (int k = 0; k < (int)(sizeof writes / sizeof writes[0]); k++)
    NT_FOREACH_KIND(nt, writes[k], w) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn && nt_ref(nt, w, "target") >= 0) wn = nt_str(nt, nt_ref(nt, w, "target"), "name");
      if (wn && sp_streq(wn, name) && chain_is_lazy_valued(c, nt_ref(nt, w, "value"))) return 1;
    }
  return 0;
}

/* May the boxed value at node recv be something `lazy` answers for: an Array, a Hash, a Range, an Enumerator, a Set or
   an object of a class of the program's that is Enumerable? Not where the facts do not bound its classes: of a value
   that is none of those the call is a NoMethodError as it stands. */
int lazy_source_reaches(Compiler *c, int recv) {
  static const int cores[] = { CORE_ARRAY, CORE_HASH, CORE_RANGE, CORE_ENUMERATOR, -1 };
  const ClsSet *s = cls_fact_node(c, recv);
  if (!s || s->all || cls_bk_has(s, CLS_BK_OTHER)) return 0;
  for (int i = 0; i < (int)(sizeof cores / sizeof cores[0]); i++) if (cls_fact_may_hold_builtin(c, recv, cores[i])) return 1;
  for (int k = 0; k < c->nclasses; k++) if (!cls_fact_excludes(c, recv, k) && an_builtin_root_enum_each(c, k, "lazy")) return 1;
  return 0;
}

/* each_slice and each_cons fuse only immediately before a terminal.
   Over a finite source desugaring can make the chain eager. */
int an_lazy_past_window(const NodeTable *nt, int call) {
  int next = an_lazy_next_call(nt, call);
  return next >= 0 && !an_lazy_terminal_fuses(nt, next);
}

/* Is call id a terminal the lazy emitters fuse a chain into
   (emit_lazy_pipeline_expr): a blockless `first`, `first(n)`, `to_a` or
   `force`? The other calls that force a Lazy (`size`, `each { }`, `eager`)
   run the chain through the Lazy's own methods. */
int an_lazy_terminal_fuses(const NodeTable *nt, int id) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "receiver") < 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  int ar = nt_ref(nt, id, "arguments");
  int ac = 0;
  if (ar >= 0) (void)nt_arr(nt, ar, "arguments", &ac);
  if (is_lazy_first(nm)) return ac <= 1;
  return is_lazy_force(nm) && ac == 0;
}

/* Is call id an `each { }` that forces a lazy chain with a stage, which
   the lazy emitters fuse too (emit_lazy_pipeline_expr): each item that
   passes the stages runs the block as it comes, and the call answers nil,
   as a Lazy with a stage does. The chain may be held in a local or
   answered by a method, as for the other terminals. An
   `each_with_index { }` is one after a with_index stage. */
int an_lazy_each_fuses(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
  if (!nm || !(sp_streq(nm, "each") || sp_streq(nm, "each_with_index")) || blk < 0 ||
      nt_kind(nt, blk) != NK_BlockNode || recv < 0 ||
      nt_ref(nt, id, "arguments") >= 0)
    return 0;
  int ch = lazy_resolve_chain(c, recv);
  if (!chain_is_lazy_valued(c, ch)) return 0;
  /* (a bare `lazy` has no stage: its each is the source's) */
  const char *top = nt_str(nt, ch, "name");
  return top && !is_lazy_name(top);
}

/* The node the nil guard of safe-navigation call id tests in place of its
   receiver, or -1. A lazy chain has no value of its own: the lazy emitters
   fuse it into the terminal that forces it (an_lazy_terminal_fuses), and a
   Lazy is never nil. So where id is such a terminal and every link from its
   receiver down to the chain's `lazy` is a `&.` (`x&.lazy&.map { }&.first`),
   the chain answers nil exactly where lazy's receiver is nil. That receiver
   is the node id's guard tests, and id, run on it, fuses the whole chain. A
   guard at each link split the chain, and the `lazy` it held alone reached no
   method. Codegen's guard (sn_guard_pending, emit_call_safe_nav_arms) and
   inference's safe-navigation rule (an_lazy_link_guarded_above) read this one
   answer. */
int an_lazy_sn_guard_src(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || !nt_safe_nav(nt, id) || !an_lazy_terminal_fuses(nt, id)) return -1;
  int lz = nt_ref(nt, id, "receiver");
  if (!chain_is_lazy_valued(c, lz)) return -1;
  while (lz >= 0 && nt_kind(nt, lz) == NK_CallNode && nt_safe_nav(nt, lz) &&
         !(nt_name_is(nt, lz, SYM_LAZY) && nt_ref(nt, lz, "block") < 0))
    lz = nt_ref(nt, lz, "receiver");
  if (lz < 0 || nt_kind(nt, lz) != NK_CallNode || !nt_safe_nav(nt, lz) || !nt_name_is(nt, lz, SYM_LAZY))
    return -1;
  int src = nt_paren_single(nt, nt_ref(nt, lz, "receiver"));
  return src >= 0 && !chain_is_lazy_valued(c, src) ? src : -1;
}

/* Is node n a link of a lazy chain whose terminal's guard tests the chain's
   source (an_lazy_sn_guard_src)? Its nil is not its own, so inference types
   it as the chain without `&.` is. */
int an_lazy_link_guarded_above(Compiler *c, int n) {
  if (!chain_is_lazy_valued(c, n)) return 0;
  int p = comp_recv_parent(c, n);
  while (p >= 0 && chain_is_lazy_valued(c, p)) p = comp_recv_parent(c, p);
  return p >= 0 && an_lazy_sn_guard_src(c, p) >= 0;
}

/* If VAR (a LocalVariableReadNode) is a single-plain-write alias for a lazy
   chain in the same scope, return the chain node so a forcing call on the
   variable can fuse it as if written inline; else -1. Models sym_static_value.
   (#2932) */
/* The local names a lazy chain may be written to: a plain write's value
   whose receivers lead to a blockless `lazy` call, or to a read of a name
   of the set (chain_is_lazy_valued's walk, with no scope asked, so more
   names than it answers for). Rebuilt when the node table changes. The
   reads asked about name another local nearly always, and the writes of
   their name, across every method of the program, were walked each time:
   a 4,000-method program spent more on it than its whole growth in the
   other passes (#11708). */
static int lzw_value_leads_lazy(const NodeTable *nt, int v, const ANameHash *names) {
  for (int cur = v, hops = 0; cur >= 0 && hops < 64; hops++) {
    NodeKind k = nt_kind(nt, cur);
    if (k == NK_LocalVariableReadNode) {
      const char *rn = nt_str(nt, cur, "name");
      return rn && anh_has(names, rn);
    }
    if (k != NK_CallNode) return 0;
    const char *nm = nt_str(nt, cur, "name");
    if (nm && sp_streq(nm, "lazy") && nt_ref(nt, cur, "block") < 0) return 1;
    cur = nt_ref(nt, cur, "receiver");
  }
  return 0;
}
static int lazy_written_name(Compiler *c, const char *vn) {
  const NodeTable *nt = c->nt;
  AnUtilCaches *au = an_util_caches(c);
  if (au->lzw.ver != nt->version || au->lzw.cnt != nt->count) {
    anh_free(&au->lzw.names); memset(&au->lzw.names, 0, sizeof au->lzw.names);
    for (int grew = 1; grew; ) {
      grew = 0;
      for (int w = comp_kind_first(c, NK_LocalVariableWriteNode); w >= 0; w = comp_kind_next(c, w)) {
        const char *wn = nt_str(nt, w, "name");
        if (!wn || anh_has(&au->lzw.names, wn) || !lzw_value_leads_lazy(nt, nt_ref(nt, w, "value"), &au->lzw.names)) continue;
        anh_add(&au->lzw.names, wn);
        grew = 1;
      }
    }
    au->lzw.ver = nt->version; au->lzw.cnt = nt->count;
  }
  return anh_has(&au->lzw.names, vn);
}
int lazy_alias_chain(Compiler *c, int var_read) {
  const NodeTable *nt = c->nt;
  if (var_read < 0 || nt_kind(nt, var_read) != NK_LocalVariableReadNode) return -1;
  const char *vn = nt_str(nt, var_read, "name");
  if (!vn) return -1;
  /* (no write of the name can hold a lazy chain: none is the one) */
  if (!lazy_written_name(c, vn)) return -1;
  Scope *sc = comp_scope_of(c, var_read);
  /* The plain writes first, through the name index: the answer is -1 unless
     there is exactly one, in this scope, whose value is a lazy chain. The
     query runs per `.first`/`.to_a`/`.force` on a local on every fixpoint
     iteration, and walked every write of five kinds each time; a local not
     holding a lazy chain now stops here. */
  int val = -1, nplain = 0;
  for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
    const char *wn = nt_str(nt, w, "name");
    /* (a local of another method's of the same name is another local) */
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    if (++nplain > 1) return -1;   /* not a single plain write */
    val = nt_ref(nt, w, "value");
  }
  if (val < 0 || !chain_is_lazy_valued(c, val)) return -1;
  /* ... and no write of another kind: an `||=`, `&&=`, `op=` or a
     multiple-assignment target makes it not a single plain write */
  static const NodeKind OTHER_WRITE_KINDS[] = {
    NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode,
    NK_LocalVariableOperatorWriteNode, NK_LocalVariableTargetNode };
  for (size_t ki = 0; ki < sizeof OTHER_WRITE_KINDS / sizeof *OTHER_WRITE_KINDS; ki++)
    NT_FOREACH_KIND(nt, OTHER_WRITE_KINDS[ki], w) {
      const char *wn = nt_str(nt, w, "name");
      if (wn && sp_streq(wn, vn) && comp_scope_of(c, w) == sc) return -1;
    }
  return val;
}

/* See compiler.h. */
int recv_is_lazy_chain(Compiler *c, int recv) {
  if (recv >= 0 && nt_kind(c->nt, recv) == NK_LocalVariableReadNode) recv = lazy_alias_chain(c, recv);
  return chain_is_lazy_valued(c, recv);
}

/* A bare call to a parameterless user method whose whole body is a lazy chain
   resolves to that chain, so `def lz; [1,2,3].lazy; end; lz.first` fuses the
   same way the inline form does. A lazy value has no runtime representation to
   return, so without this the method body is simply not emittable (#3358).
   Restricted to a self-independent chain -- no self, ivar, or local read --
   because the chain is re-emitted at the CALL SITE, where the callee's
   receiver and locals are not in scope. */
static NtWalkAction lazy_chain_self_free_cb(const NodeTable *nt, int id, int d, void *ud) {
  int base = *(const int *)ud;
  NodeKind k = nt_kind(nt, id);
  /* a block body binds its own params, so its reads are its own */
  if (d > 0 && k == NK_BlockNode) return NT_WALK_SKIP;
  if (base + d > 32) return NT_WALK_STOP;
  if (k == NK_SelfNode || k == NK_InstanceVariableReadNode ||
      k == NK_LocalVariableReadNode || k == NK_ClassVariableReadNode)
    return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
static int lazy_chain_self_free(Compiler *c, int node, int depth) {
  if (node < 0 || depth > 32) return 0;
  return !nt_walk_preorder(c->nt, node, lazy_chain_self_free_cb, &depth);
}
int lazy_method_chain(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return -1;
  if (nt_ref(nt, call, "receiver") >= 0 || nt_ref(nt, call, "block") >= 0) return -1;
  { int ar = nt_ref(nt, call, "arguments"); int ac = 0;
    if (ar >= 0) nt_arr(nt, ar, "arguments", &ac);
    if (ac != 0) return -1; }
  const char *nm = nt_str(nt, call, "name");
  if (!nm) return -1;
  int m = call_target(c, call, -1, nm, CT_TOP, NULL);
  if (m < 0 || c->scopes[m].nparams != 0) return -1;
  int body = c->scopes[m].body;
  if (body < 0) return -1;
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  if (!st || n < 1 || n > 2) return -1;
  int ch = st[n - 1];
  /* (a body that writes the chain to a local and answers the write, `x = src.lazy`, or the local after
     it, `x = src.lazy; x`, answers the chain) */
  if (n == 2) {
    const char *wn = nt_kind(nt, st[0]) == NK_LocalVariableWriteNode ? nt_str(nt, st[0], "name") : NULL;
    const char *rn = nt_kind(nt, ch) == NK_LocalVariableReadNode ? nt_str(nt, ch, "name") : NULL;
    if (!wn || !rn || !sp_streq(wn, rn)) return -1;
    ch = st[0];
  }
  if (nt_kind(nt, ch) == NK_LocalVariableWriteNode) ch = nt_ref(nt, ch, "value");
  if (!chain_is_lazy_valued(c, ch)) return -1;
  if (!lazy_chain_self_free(c, ch, 0)) return -1;
  /* (a `return` or a `__method__` in its blocks is the method's) */
  return nt_subtree_has_kind(nt, ch, NK_ReturnNode) || nt_subtree_has_name(nt, ch, "__method__") ? -1 : ch;
}
int lazy_resolve_chain(Compiler *c, int n) {
  int a = lazy_alias_chain(c, n);
  if (a < 0) a = lazy_method_chain(c, n);
  return a >= 0 ? a : n;
}

/* The anonymous struct class synthesized for a `k = Struct.new(:a, :b)`
   VALUE node (the write is the class's def_node), or -1. Lets the value
   type as TY_CLASS and emit as the class object. */
/* The first member name that appears more than once in a Struct.new(...) /
   Data.define(...) call's argument list, or NULL. CRuby raises ArgumentError
   ("duplicate member") for such a definition (#2705). */
const char *struct_call_dup_member(Compiler *c, int callnode) {
  const NodeTable *nt = c->nt;
  if (callnode < 0) return NULL;
  int an; const int *argv = nt_call_args(nt, callnode, &an);
  if (!argv) return NULL;
  for (int a = 0; a < an; a++) {
    if (nt_kind(nt, argv[a]) != NK_SymbolNode) continue;
    const char *m = nt_str(nt, argv[a], "value");
    if (!m) continue;
    for (int b = 0; b < a; b++) {
      if (nt_kind(nt, argv[b]) != NK_SymbolNode) continue;
      const char *m2 = nt_str(nt, argv[b], "value");
      if (m2 && sp_streq(m2, m)) return m;
    }
  }
  return NULL;
}

int anon_struct_ci_for_value(Compiler *c, int val) {
  const NodeTable *nt = c->nt;
  if (val < 0) return -1;
  /* Anonymous structs number a handful at most while c->classes can hold
     hundreds, and this runs per candidate receiver: collect the anon subset
     once instead of rescanning every class on each call. */
  if (!c->anon_struct_ids_valid) {
    int *ids = malloc((size_t)(c->nclasses > 0 ? c->nclasses : 1) * sizeof(int));
    if (ids) {
      free(c->anon_struct_ids);
      c->anon_struct_ids = ids;
      c->n_anon_struct_ids = 0;
      for (int k = 0; k < c->nclasses; k++)
        if (c->classes[k].is_anon_struct || c->classes[k].record_call1) c->anon_struct_ids[c->n_anon_struct_ids++] = k;
      c->anon_struct_ids_valid = 1;
    }
    else {
      for (int k = 0; k < c->nclasses; k++) {
        if (c->classes[k].record_call1 == val + 1) return k;
        if (!c->classes[k].is_anon_struct) continue;
        int w = c->classes[k].def_node;
        if (w >= 0 && (nt_ref(nt, w, "value") == val || w == val)) return k;
      }
      return -1;
    }
  }
  for (int q = 0; q < c->n_anon_struct_ids; q++) {
    int k = c->anon_struct_ids[q];
    if (c->classes[k].record_call1) {
      if (c->classes[k].record_call1 == val + 1) return k;
      continue;
    }
    int w = c->classes[k].def_node;
    /* keyed by a write node (k = Struct.new -> def_node's value is the call),
       or, for an inline `Data.define(...).method(...)` receiver, keyed by the
       struct/data call node itself (def_node IS that call). #2682 */
    if (w >= 0 && (nt_ref(nt, w, "value") == val || w == val)) return k;
  }
  return -1;
}

/* Only a constructor at this very use can evaluate d here. Following
   a local's write would replay its effects or read a reassigned value. */
int hash_new_direct_default_arg(Compiler *c, int recv) {
  return recv >= 0 && nt_kind(c->nt, recv) == NK_CallNode ? hash_new_default_arg(c, recv) : -1;
}

static int hash_new_default_arg_compute(Compiler *c, int recv);

/* For value-type inference we can also follow a local to its sole
   constructor. Cache those walks while the scope index is frozen and
   discard the cache when its epoch changes. */
int hash_new_default_arg(Compiler *c, int recv) {
  if (recv < 0) return -1;
  if (!comp_scope_index_is_frozen() || recv >= c->node_cap)
    return hash_new_default_arg_compute(c, recv);
  unsigned gen = comp_scope_index_gen();
  if (!c->hash_default_arg_memo || c->hash_default_arg_memo_cap < c->node_cap) {
    free(c->hash_default_arg_memo);
    c->hash_default_arg_memo = malloc((size_t)c->node_cap * sizeof(int));
    c->hash_default_arg_memo_cap = c->hash_default_arg_memo ? c->node_cap : 0;
    c->hash_default_arg_memo_gen = gen - 1u; /* force the re-init below */
  }
  if (!c->hash_default_arg_memo) return hash_new_default_arg_compute(c, recv);
  if (c->hash_default_arg_memo_gen != gen) {
    for (int i = 0; i < c->hash_default_arg_memo_cap; i++) c->hash_default_arg_memo[i] = INT_MIN;
    c->hash_default_arg_memo_gen = gen;
  }
  if (c->hash_default_arg_memo[recv] != INT_MIN) return c->hash_default_arg_memo[recv];
  /* Mark the slot resolved-but-dynamic (-1) before recomputing: the compute
     recurses through a local's writes, which can re-enter for this same node
     via a write cycle (`a = b; b = a`). -1 is the correct conservative result
     for such a cyclic (non-single-Hash.new) definition and breaks the cycle;
     the real result overwrites it below. */
  c->hash_default_arg_memo[recv] = -1;
  int r = hash_new_default_arg_compute(c, recv);
  c->hash_default_arg_memo[recv] = r;
  return r;
}

static int hash_new_default_arg_compute(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) == NK_NONE) return -1;
  /* A single matching same-scope write supplies the default type. */
  if (nt_kind(nt, recv) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, recv, "name");
    if (!vn) return -1;
    Scope *sc = comp_scope_of(c, recv);
    if (!sc) return -1;
    int found = -1;
    for (int w = comp_lvw_first_valued(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_valued(c, w, (int)(sc - c->scopes), vn)) {
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
      int val = nt_ref(nt, w, "value");
      int dn = val >= 0 ? hash_new_default_arg(c, val) : -1;
      if (dn < 0) return -1;                 /* a non-matching write: dynamic */
      if (found >= 0) return -1;             /* multiple writes: dynamic */
      found = dn;
    }
    return found;
  }
  if (!cplan_plain_hash_new(c, recv, 1)) return -1;
  int ac;
  const int *av = nt_call_args(nt, recv, &ac);
  return ac == 1 ? av[0] : -1;
}

/* Ivar `nm` of class `cid`'s instances, for the element marking: the slot
   of the topmost ancestor that carries it. A subclass copies its parent's
   slot and a method the parent defines reads the parent's, so a mark made
   through the subclass (`k2.arr << v`, a child method's `@arr << v`) sits
   where the whole family reads it. */
int nullable_elem_ivar_in(const Compiler *c, int cid, const char *nm, ClassInfo **out) {
  int iv = -1;
  for (; nm && cid >= 0 && cid < c->nclasses; cid = c->classes[cid].parent) {
    int k = comp_ivar_index(&c->classes[cid], nm);
    if (k < 0) break;
    *out = &c->classes[cid]; iv = k;
  }
  return iv;
}

/* The ivar an ivar read/write node names, for the element marking. */
int nullable_elem_ivar(Compiler *c, int at, ClassInfo **out) {
  Scope *s = comp_scope_of(c, at);
  int cid = s ? s->class_id : -1;
  if (cid < 0) cid = c->toplevel_class;
  return nullable_elem_ivar_in(c, cid, nt_str(c->nt, at, "name"), out);
}

/* The value type a `Hash.new(d)` default contributes to its hash's value
   type. An empty `[]` or `{}` default infers no element type of its own, but
   it is still a non-scalar value the hash answers on a miss, so it widens the
   value to poly rather than vanishing into the unify -- the rule the nested
   hash-literal typing already applies to an unresolved element (#4000). */
TyKind hash_default_value_ty(Compiler *c, int dn) {
  if (dn < 0) return TY_UNKNOWN;
  TyKind t = infer_type(c, dn);
  if (t != TY_UNKNOWN) return t;
  NodeKind k = nt_kind(c->nt, dn);
  if (k == NK_ArrayNode || k == NK_HashNode || k == NK_KeywordHashNode) return TY_POLY;
  return TY_UNKNOWN;
}

/* The value type the `Hash.new(d)` defaults of a local or an ivar receiver contribute, TY_UNKNOWN for none. The local
   half is hash_new_default_arg's own; the ivar half joins the defaults of the ivar's writes in the class, or in the
   main object: `@h ||= Hash.new(1.5)` answers its default on a miss as `@h = Hash.new(1.5)` does. */
TyKind recv_hash_default_value_ty(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return TY_UNKNOWN;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_LocalVariableReadNode) return hash_default_value_ty(c, hash_new_default_arg(c, recv));
  if (rk != NK_InstanceVariableReadNode) return TY_UNKNOWN;
  const char *ivn = nt_str(nt, recv, "name");
  Scope *rs = comp_scope_of(c, recv);
  if (!ivn || !rs) return TY_UNKNOWN;
  int cls = ivd_class(c, rs);
  TyKind t = TY_UNKNOWN;
  for (int r = ivd_first(c, ivn, cls); r >= 0; r = ivd_next(r)) {
    int w = ivd_node(r);
    Scope *ws = comp_scope_of(c, w);
    if (ws && ivd_class(c, ws) == cls && sp_streq(nt_str(nt, w, "name"), ivn))
      t = ty_unify(t, hash_default_value_ty(c, hash_new_default_arg(c, nt_ref(nt, w, "value"))));
  }
  return t;
}

/* The key of the value constant class or module RK (CG_OBJECT: Object, not
   reopened) holds under leaf CONSTNAME, by the load record: the entity its
   writes in RK's bodies and through its path (`RK::CONSTNAME = v`, through
   an alias of RK too) made, elab_const_owned_key. NULL when it holds none.
   (A descendant writing the leaf as its own does not take it from RK: a
   read whose receiver may be that descendant at run time, `self` in RK's
   class method, is the caller's question, const_get_recv_class_for.) */
/* The leaf of a constant key: X of A__B__X, the key itself when flat */
const char *const_key_leaf(const char *key) {
  const char *leaf = key, *q;
  for (q = key; (q = strstr(q, "__")); q += 2) leaf = q + 2;
  return leaf;
}
static const char *const_value_owned_key(Compiler *c, int rk, const char *constname) {
  if (!constname) return NULL;
  /* a qualified key (A__B__NM) passed as the name names the entity itself:
     it is RK's when the record keys RK's NM so */
  const char *leaf = const_key_leaf(constname);
  const char *rec = elab_const_owned_key(c, rk, leaf);
  if (!rec || (leaf != constname && !sp_streq(rec, constname))) return NULL;
  return rec;
}
static int const_value_owned(Compiler *c, int rk, const char *constname) {
  return const_value_owned_key(c, rk, constname) != NULL;
}
/* The classes of each name's leaf, ascending, while a caller asks const_get
   of every class in turn (const_get_leaves_begin .. _end): the class table
   does not change in that stretch, and each ask walked every class once per
   ancestor. Outside it the walks below run as they are. */
static ANameHash g_cgl_leaves;
static int *g_cgl_first, *g_cgl_next;
static const Compiler *g_cgl_c;
void const_get_leaves_begin(Compiler *c) {
  const_get_leaves_end();
  size_t n = (size_t)(c->nclasses > 0 ? c->nclasses : 1);
  g_cgl_first = sp_xmalloc(sizeof(int) * n);
  g_cgl_next = sp_xmalloc(sizeof(int) * n);
  int *last = sp_xmalloc(sizeof(int) * n);
  for (int k = 0; k < c->nclasses; k++) {
    g_cgl_next[k] = -1;
    const char *rn = class_ruby_name(c, k), *l = rn ? strrchr(rn, ':') : NULL;
    if (!rn) continue;
    const char *leaf = l ? l + 1 : rn;
    int h = anh_find(&g_cgl_leaves, leaf);
    if (h < 0) { anh_add(&g_cgl_leaves, leaf); h = g_cgl_leaves.n - 1; g_cgl_first[h] = k; }
    else g_cgl_next[last[h]] = k;
    last[h] = k;
  }
  free(last);
  g_cgl_c = c;
}
void const_get_leaves_end(void) {
  anh_free(&g_cgl_leaves); memset(&g_cgl_leaves, 0, sizeof g_cgl_leaves);
  free(g_cgl_first); free(g_cgl_next);
  g_cgl_first = g_cgl_next = NULL;
  g_cgl_c = NULL;
}
/* begin, unless a caller further out has it up: 1 where the asker ends it */
int const_get_leaves_open(Compiler *c) {
  if (g_cgl_c == c) return 0;
  const_get_leaves_begin(c);
  return 1;
}
/* The first class of leaf LEAF, -1 for none, while the index is up. */
static int cgl_first(const char *leaf) {
  int h = anh_find(&g_cgl_leaves, leaf);
  return h >= 0 ? g_cgl_first[h] : -1;
}
/* The class nested directly in class or module O under the leaf LEAF (its
   key may be qualified, `O__LEAF`, when another constant or class shares the
   leaf), or -1. Reuses ensure_encl_children's enclosing-class child index. */
static int class_nested_leaf(Compiler *c, int o, const char *leaf) {
  if (o < 0) return -1;
  if (g_cgl_c == c) {
    for (int k = cgl_first(leaf); k >= 0; k = g_cgl_next[k])
      if (c->classes[k].enclosing_class == o) return k;
    return -1;
  }
  if (o >= c->nclasses) return -1;
  /* (not every class in turn: a const_get on a value of any class asked once per class) */
  ensure_encl_children(c);
  AnUtilCaches *au = an_util_caches(c);
  for (int k = au->encl.head[o]; k >= 0; k = au->encl.next[k]) {
    const char *rn = class_ruby_name(c, k), *l = rn ? strrchr(rn, ':') : NULL;
    if (rn && sp_streq(l ? l + 1 : rn, leaf)) return k;
  }
  return -1;
}
/* Is any class or module of the program named LEAF, at any nesting? */
static int class_leaf_any(Compiler *c, const char *leaf) {
  if (g_cgl_c == c) return cgl_first(leaf) >= 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *rn = class_ruby_name(c, k), *l = rn ? strrchr(rn, ':') : NULL;
    if (rn && sp_streq(l ? l + 1 : rn, leaf)) return 1;
  }
  return 0;
}
/* Does class or module RK hold constant CONSTNAME itself -- a value
   written in its body, or a class or module nested in it? A receiver the
   class table lacks (CG_UNTABLED) holds none: its header would have made
   it a class. */
int cg_is_untabled(int rk) { return rk <= CG_UNTABLED; }
const char *cg_recv_builtin_name(int rk) {
  if (rk == CG_OBJECT) return "Object";
  const BuiltinClass *r = rk < CG_UNTABLED ? builtin_class_at(CG_UNTABLED - 1 - rk) : NULL;
  return r ? r->name : NULL;
}
/* Does the builtin class or module BN hold a constant NM of its own (Float::DIG) that the program writes none over? */
static int builtin_own_const(Compiler *c, const char *bn, const char *nm) {
  if (!bn || !nm) return 0;
  return (is_io_class_name(bn) ? builtin_io_const_own_name(c, bn, nm) : builtin_scoped_const_type(c, -1, bn, nm) != TY_UNKNOWN) &&
         !program_writes_const_in(c, bn, nm);
}
/* ...the one class K of the table, or the receiver K of no class, names */
static int cg_builtin_own_const(Compiler *c, int k, const char *nm) {
  return k != CG_NONE && builtin_own_const(c, k < 0 ? cg_recv_builtin_name(k) : c->classes[k].is_builtin_const ? c->classes[k].name : NULL, nm);
}
/* See compiler.h. */
TyKind const_class_builtin_type(Compiler *c, int k, const char *nm) {
  return cg_builtin_own_const(c, k, nm) ? builtin_scoped_const_type(c, -1, c->classes[k].name, nm) : TY_UNKNOWN;
}
/* See compiler.h. */
int const_path_on_builtin_own(Compiler *c, int id) {
  int par = nt_ref(c->nt, id, "parent");
  const char *pn = par >= 0 ? nt_str(c->nt, par, "name") : NULL;
  if (!pn || !(is_builtin_class_name(pn) || is_builtin_module_name(pn))) return 0;
  return builtin_own_const(c, const_node_builtin_name(c, par), nt_str(c->nt, id, "name"));
}
int const_owned_by_class(Compiler *c, int rk, const char *constname) {
  /* a builtin's own: a class a header made under it (`class String::Helper`) */
  const char *rb = rk == CG_NONE || !constname ? NULL : rk < 0 ? cg_recv_builtin_name(rk) :
                   rk < c->nclasses && c->classes[rk].is_builtin_const ? c->classes[rk].name : NULL;
  if (rb && !is_object_base_name(rb) && !strstr(constname, "::")) {
    char path[320];
    snprintf(path, sizeof path, "%s::%s", rb, constname);
    if (comp_class_at_ruby_path(c, path) >= 0) return 1;
  }
  if (cg_builtin_own_const(c, rk, constname)) return 1;
  if (rk == CG_NONE || cg_is_untabled(rk) || !constname) return 0;
  if ((rk == CG_OBJECT || rk == comp_core_class(c, CORE_OBJECT)) && const_name_resolves_top_level(c, constname)) return 1;
  if (const_value_owned(c, rk, constname)) return 1;
  return class_nested_leaf(c, rk, constname) >= 0;
}
/* The module a `recv.const_get` searches: a constant receiver's class, or
   for `self` the class or module whose method or body the call is in.
   Object, when no class of the program reopens it, is CG_OBJECT; a name
   the class table lacks, CG_UNTABLED; no receiver the call names, CG_NONE. */
/* ...for a read of leaf NAME: `self` in a class method whose class a
   descendant writes NAME as its own is the run-time class, not the method's
   (CG_NONE: dynamic), as `self::NAME` and `self.const_get(:NAME)` find the
   descendant's (#10787) */
int const_get_recv_class_for(Compiler *c, int call, int recv, const char *name) {
  int k = const_get_recv_class(c, call, recv);
  if (k >= 0 && name && recv >= 0 && nt_kind(c->nt, recv) == NK_SelfNode) {
    Scope *s = comp_scope_of(c, call);
    if (s && s->is_cmethod && elab_const_descendant_writes(c, k, name)) return CG_NONE;
  }
  return k;
}
int const_get_recv_class(Compiler *c, int call, int recv) {
  const NodeTable *nt = c->nt;
  NodeKind rk = nt_kind(nt, recv);
  if (nt_is_const_ref_kind(rk)) {
    const char *nm = key_name(c, recv);
    if (!nm) return CG_NONE;
    int k = const_node_class_index(c, recv);
    if (k >= 0) return k;
    if (builtin_core_class_slot(nm) == CORE_OBJECT) return CG_OBJECT;
    /* a builtin class or module: its row, so the lookup knows its ancestors */
    if (is_builtin_class_name(nm) || is_builtin_module_name(nm)) {
      const BuiltinClass *r;
      for (int i = 0; (r = builtin_class_at(i)) != NULL; i++)
        if (sp_streq(r->name, nm)) return CG_UNTABLED - 1 - i;
    }
    return CG_UNTABLED;
  }
  if (rk == NK_SelfNode) {
    Scope *s = comp_scope_of(c, call);
    if (s && s->class_id >= 0 && s->class_id < c->nclasses && c->classes[s->class_id].name) return s->class_id;
  }
  return CG_NONE;
}
/* The class or module a `recv.const_set` sets its constant in, when the
   analysis knows it: a constant naming one, a local holding one class,
   `self.class` of a class with no subclass, or self in a class method of a
   class with none (or of a module); -1 otherwise. */
static int const_set_recv_ci(Compiler *c, int call, int recv) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, recv) == NK_SelfNode) {
    Scope *s = comp_scope_of(c, call);
    int cid = s && s->is_cmethod ? s->class_id : -1;
    if (cid < 0 || cid >= c->nclasses) return -1;
    for (int j = 0; j < c->nclasses; j++) if (c->classes[j].parent == cid) return -1;
    return cid;
  }
  int ci = class_recv_static_ci(c, recv);
  return ci >= 0 ? ci : self_class_static_ci(c, recv);
}
/* Where `recv.const_set(:N, v)`, N a literal, stores when it is left a call
   (desugar_const_set_write lowers the ones on a constant naming a class or
   module of the program, unless the program defines a const_set of its
   own). Object's sets the top-level N. A receiver whose class the analysis
   knows sets that class's own N: CS_SLOT with its key in *key, or CS_NONE
   when the class holds none (a new constant has no storage). A receiver
   known only at run time keeps the one slot of N when N is one owner's
   (CS_SLOT), and is CS_AMBIG when constants of more than one owner share N
   (the constant qualifier keyed them apart). */
int const_set_slot(Compiler *c, int call, const char *n, const char **key) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver");
  *key = NULL;
  if (recv < 0 || !n) return CS_NONE;
  NodeKind rk = nt_kind(nt, recv);
  const char *rn = nt_is_const_ref_kind(rk) ? nt_str(nt, recv, "name") : NULL;
  int ci = rn && is_object_base_name(rn) ? -1 : const_set_recv_ci(c, call, recv);
  const char *cn = ci >= 0 ? c->classes[ci].name : NULL;
  if ((rn && is_object_base_name(rn)) || (cn && is_object_base_name(cn))) {
    *key = comp_const(c, n) ? n : NULL;
  } else if (cn) {
    *key = const_value_owned_key(c, ci, n);
  } else if (elab_const_leaf_collides(c, n)) {
    *key = elab_const_sole_key(c, n);
    if (!*key) return CS_AMBIG;
  } else {
    *key = comp_const(c, n) ? n : NULL;
  }
  return *key ? CS_SLOT : CS_NONE;
}
/* The class or module whose constant `recv.const_set(:N, v)` sets, N keyed
   KEY by const_set_slot, where the receiver is known only at run time and so
   may be another one: its index, -1 for Object's; -2 where the receiver is
   the owner for certain. */
int const_set_owner_to_check(Compiler *c, int call, const char *n, const char *key) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver");
  const char *rn = nt_is_const_ref_kind(nt_kind(nt, recv)) ? nt_str(nt, recv, "name") : NULL;
  if ((rn && is_object_base_name(rn)) || const_set_recv_ci(c, call, recv) >= 0) return -2;
  for (int k = 0; k < c->nclasses; k++) {
    const char *own = const_value_owned_key(c, k, n);
    if (own && sp_streq(own, key)) return is_object_base_name(c->classes[k].name) ? -1 : k;
  }
  return -1;
}
/* May `R.const_get(:N)` read the constant or class keyed N in the flat
   namespace, R's class rk? Always when R is known only at run time
   (CG_NONE). Else only when R sees N: N is a top-level constant (Object's,
   which every class and module reaches), or R's class, an ancestor or a
   module they include holds N. A builtin class R (Integer, CG_UNTABLED)
   sees what a program's reopening of a builtin class or module, or of
   Object or Kernel, holds, includes or prepends, and what a top-level
   `include` mixes into Object. `class A; X = 1; end;
   Integer.const_get(:X)` is CRuby's NameError: X is A's alone. */
int const_seen_by_class(Compiler *c, int k, const char *cgn);
/* Does builtin RB's constant lookup reach the class or module named KN:
   one of RB's ancestors, or for a module one of Object's, which its lookup
   goes on to? -1 when RB's ancestors are not known. */
static int cg_builtin_reaches(const char *rb, const char *kn) {
  if (!rb || !builtin_ancestor_at(rb, 0)) return -1;
  for (int pass = 0; pass < 2; pass++) {
    if (pass && !is_builtin_module_name(rb)) break;
    const char *b = pass ? "Object" : rb, *a;
    for (int i = 0; (a = builtin_ancestor_at(b, i)) != NULL; i++)
      if (sp_streq(a, kn)) return 1;
  }
  return 0;
}
static int cg_root_member(Compiler *c, const char *root, const char *leaf) {
  char path[320];
  if (snprintf(path, sizeof path, "%s::%s", root, leaf) >= (int)sizeof path) return -1;
  return comp_class_at_ruby_path(c, path);
}
/* The class a header made under Kernel or BasicObject by its leaf (`module
   Kernel::Helper`), which every lookup ends at, past Object's own of the
   name: Object's ancestors close each class's and module's; -1 for none,
   or where Object has the name itself. RK is the receiver the lookup
   starts at. */
static int cg_object_tail_member(Compiler *c, int rk, const char *cgn) {
  if (!cgn || strstr(cgn, "::")) return -1;
  /* (a class below BasicObject reaches no Object and no Kernel) */
  int bare = rk >= 0 && rk < c->nclasses && class_below_object(c, rk);
  if (!bare && (comp_class_at_ruby_path(c, cgn) >= 0 || const_name_resolves_top_level(c, cgn))) return -1;
  const char *const top[2] = { "Kernel", "BasicObject" };
  for (int i = bare; i < 2; i++) {
    int k = cg_root_member(c, top[i], cgn);
    if (k >= 0) return k;
  }
  return -1;
}
/* The class a header made under builtin RB, or under one of the builtins
   RB's lookup goes through, by its leaf (`class String::Helper` for
   `String.const_get(:Helper)`): the first in the lookup's order; -1 for
   none. A class of that leaf elsewhere in the program is not it. */
static int cg_builtin_member(Compiler *c, const char *rb, const char *cgn) {
  if (!rb || !cgn || strstr(cgn, "::")) return -1;
  char path[320];
  const char *a = rb;
  for (int i = 0; a; a = builtin_ancestor_at(rb, i++)) {
    if (i > 0 && sp_streq(a, rb)) continue;
    /* (Object's own is no builtin's member: the caller's lookup has it) */
    if (sp_streq(a, "Object") && (comp_class_at_ruby_path(c, cgn) >= 0 || const_name_resolves_top_level(c, cgn))) return -1;
    snprintf(path, sizeof path, "%s::%s", a, cgn);
    int k = comp_class_at_ruby_path(c, path);
    if (k >= 0) return k;
  }
  return cg_object_tail_member(c, CG_NONE, cgn);
}
int cg_flat_seen(Compiler *c, int rk, const char *cgn) {
  if (cg_builtin_own_const(c, rk, cgn)) return 0;   /* (the builtin's hides it) */
  if (rk == CG_NONE || const_name_resolves_top_level(c, cgn)) return 1;
  /* a top-level `include M` mixes M into Object, which every receiver
     below BasicObject reaches */
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (const_seen_by_class(c, c->toplevel_includes[i], cgn)) return 1;
  if (rk >= 0) return const_seen_by_class(c, rk, cgn);
  /* a builtin receiver (Object, Integer, Comparable) sees what the
     program's reopenings of its ancestors hold: Object.const_get(:N) does
     not find Comparable's N, nor Integer's Enumerable's */
  const char *rb = cg_recv_builtin_name(rk);
  for (int k = 0; k < c->nclasses; k++) {
    const char *kn = c->classes[k].name;
    if (!kn || !(is_builtin_reopen(kn) || is_object_root(kn) || is_builtin_module_const_name(kn))) continue;
    if (!cg_builtin_reaches(rb, kn)) continue;
    if (const_seen_by_class(c, k, cgn)) return 1;
  }
  /* a class of the table declared under a builtin by its qualified name
     (a native_struct "IO::Buffer", keyed by its leaf with no link to the
     builtin): seen from that builtin and what has it as an ancestor */
  for (int k = 0; rb && cgn && k < c->nclasses; k++) {
    const char *rn = class_ruby_name(c, k), *sep = rn ? strstr(rn, "::") : NULL;
    if (!sep || strstr(sep + 2, "::") || !sp_streq(sep + 2, cgn) || (size_t)(sep - rn) >= 128) continue;
    char outer[128];
    memcpy(outer, rn, (size_t)(sep - rn)); outer[sep - rn] = '\0';
    if (cg_builtin_reaches(rb, outer) == 1) return 1;
  }
  return 0;
}

/* What `R.const_get(:N)` reads. Like Ruby, R first and then each superclass,
   taking at each the value constant or the class it holds under N; past them
   the top-level constant or the class keyed N. Constants live in one flat
   namespace keyed by the leaf, so N may be both a class and a value constant
   of the program: the value when R or a superclass holds it first, else the
   class. Answers the value's key (N, or the qualified name R's own carries)
   or NULL with *cls the class, -1 when there is neither. RK is R's class
   (CG_NONE, CG_OBJECT, CG_UNTABLED when it has none, is Object not reopened,
   or is a name the class table lacks). */
/* A leading :: starts at Object, even when the receiver is unknown.
   CG_NONE would let a sole nested value stand in for the root. */
int const_root_class(Compiler *c) {
  int k = comp_core_class(c, CORE_OBJECT);
  return k >= 0 ? k : CG_OBJECT;
}

int const_get_recv_below_object(Compiler *c, int rk) {
  return rk >= 0 ? class_below_object(c, rk) : cg_builtin_reaches(cg_recv_builtin_name(rk), "Object") == 0;
}

/* Once program slots have been checked, a loaded class can still be
   represented by its builtin name alone. */
const char *const_get_builtin_name(Compiler *c, int rk, const char *path, int inherit) {
  if (!path) return NULL;
  int root = !strncmp(path, "::", 2);
  const char *name = root ? path + 2 : path;
  if (!is_builtin_class_name(name) && !is_builtin_module_name(name) && !is_loaded_stdlib_class(name))
    return NULL;
  if (!root && rk != const_root_class(c)) {
    if (!inherit) return NULL;
    if (!sp_streq(name, "BasicObject") && const_get_recv_below_object(c, rk))
      return NULL;
  }
  /* A relative qualified path ("Process::Status") whose first segment resolves
     in rk to a nested or shadowing constant fails on that lookup. */
  const char *sep = !root ? strstr(name, "::") : NULL;
  if (sep && rk != CG_NONE) {
    char seg[256];
    size_t l = (size_t)(sep - name);
    if (l > 0 && l < sizeof seg) {
      memcpy(seg, name, l); seg[l] = '\0';
      int k = -1;
      const char *vk = const_get_resolve(c, rk, seg, &k);
      if (vk) return NULL;
      if (k >= 0 && (c->classes[k].enclosing_class >= 0 || !sp_streq(c->classes[k].name, seg)))
        return NULL;
    }
  }
  return name;
}

static int g_cgr_superclass_only;   /* const_get_resolve_at's walk of the superclasses alone */
const char *const_get_resolve(Compiler *c, int rk, const char *cgn, int *cls) {
  *cls = -1;
  /* A qualified path ("A::B", "::A::B") is read segment by segment: each
     but the last names a class or module, which the next is looked up in,
     a leading `::` from the top level; a segment that is none is the
     NameError of the whole path. */
  if (cgn && strstr(cgn, "::")) {
    const char *p = cgn;
    int cur = rk;
    if (p[0] == ':' && p[1] == ':') { p += 2; cur = const_root_class(c); }
    for (const char *sep; (sep = strstr(p, "::")); p = sep + 2) {
      char seg[256];
      size_t l = (size_t)(sep - p);
      if (l == 0 || l >= sizeof seg) return NULL;
      memcpy(seg, p, l); seg[l] = '\0';
      int k = -1;
      if (const_get_resolve(c, cur, seg, &k) || k < 0) return NULL;
      cur = k;
    }
    return *p ? const_get_resolve(c, cur, p, cls) : NULL;
  }
  if (rk == CG_NONE) {
    const char *key = elab_const_sole_key(c, cgn);
    LocalVar *v = key ? comp_const(c, key) : NULL;
    if (v && v->type != TY_UNKNOWN) return key;
  }
  if (cg_builtin_own_const(c, rk, cgn)) return NULL;
  LocalVar *cv = comp_const(c, cgn);
  /* the common case, one constant of that leaf and no class: no body scan */
  if (cv && cv->type != TY_UNKNOWN && !elab_const_leaf_collides(c, cgn) && !class_leaf_any(c, cgn) &&
      cg_flat_seen(c, rk, cgn)) return cgn;
  /* R's ancestors in CRuby's order: the modules R prepends and includes
     come before its superclass. Past them (Object), the superclass walk. */
  int anc[256], nanc = g_cgr_superclass_only ? 0 : const_lookup_order(c, rk, anc, 256);
  for (int i = 0; i < nanc; i++) {
    int k = anc[i];
    const char *own = const_value_owned_key(c, k, cgn);
    LocalVar *ov = own ? comp_const(c, own) : NULL;
    if (ov && ov->type != TY_UNKNOWN) return own;
    int nk = class_nested_leaf(c, k, cgn);
    if (nk >= 0) { *cls = nk; return NULL; }
  }
  for (int k = rk, n = 0; k >= 0 && n < 64; k = c->classes[k].parent, n++) {
    const char *own = const_value_owned_key(c, k, cgn);
    if (own) {
      LocalVar *ov = comp_const(c, own);
      if (ov && ov->type != TY_UNKNOWN) return own;
    }
    int nk = class_nested_leaf(c, k, cgn);
    if (nk >= 0) { *cls = nk; return NULL; }
  }
  /* Object, when no class reopens it: its body still counts */
  if (rk == CG_OBJECT) {
    const char *own = const_value_owned_key(c, rk, cgn);
    LocalVar *ov = own ? comp_const(c, own) : NULL;
    if (ov && ov->type != TY_UNKNOWN) return own;
  }
  /* a builtin's own class, or one of a builtin its lookup goes through */
  const char *rb = rk == CG_NONE ? NULL : rk < 0 ? cg_recv_builtin_name(rk) :
                   rk < c->nclasses && c->classes[rk].is_builtin_const ? c->classes[rk].name : NULL;
  if (rb && (*cls = cg_builtin_member(c, rb, cgn)) >= 0) return NULL;
  if (!rb && rk != CG_NONE && (*cls = cg_object_tail_member(c, rk, cgn)) >= 0) return NULL;
  *cls = -1;
  if (!cg_flat_seen(c, rk, cgn)) return NULL;
  *cls = comp_class_at_ruby_path(c, cgn);
  if (*cls < 0 && (rk == CG_NONE || cg_is_untabled(rk)) && cgn && comp_class_c_name_exists(c, cgn)) {
    for (int j = 0; j < c->nclasses; j++)
      if (c->classes[j].name && sp_streq(c->classes[j].name, cgn)) { *cls = j; break; }
  }
  if (!cv || cv->type == TY_UNKNOWN) return NULL;
  return *cls < 0 ? cgn : NULL;
}
/* An unknown owner can see either the program's single nested value or
   the loaded class. The result needs a boxed slot even for a literal key. */
int const_get_library_choice(Compiler *c, int rk, const char *name, int inherit) {
  return rk == CG_NONE && inherit && name && elab_const_sole_key(c, name) != NULL;
}

/* Does `recv.const_get(:N)`, with recv a class value known only
   at run time, need a check of recv's class before it reads slot KEY? Yes
   when some class of the program does not see N while every class that
   does reads that same slot, and no builtin or top-level path sees it:
   CRuby's NameError for the others. A class whose N is another slot or a
   class keeps the old read (the typing chose KEY's type). */
int const_get_value_guard(Compiler *c, int recv, int rk, const char *cgn, const char *key, int inherit) {
  const NodeTable *nt = c->nt;
  if (rk != CG_NONE || !inherit || !cgn || !key || strstr(cgn, "::") || recv < 0) return 0;
  NodeKind k0 = nt_kind(nt, recv);
  if (k0 == NK_ConstantReadNode || k0 == NK_ConstantPathNode || k0 == NK_SelfNode) return 0;
  TyKind rt = infer_type(c, recv);
  if (rt != TY_CLASS && rt != TY_POLY) return 0;
  if (const_name_resolves_top_level(c, cgn) || cg_flat_seen(c, CG_UNTABLED, cgn)) return 0;
  /* (every class is asked: the class leaves by an index, not by the names of each one's nested classes) */
  int own = const_get_leaves_open(c), miss = 0, sees = 1;
  for (int k = 0; k < c->nclasses && sees; k++) {
    if (!c->classes[k].name) continue;
    int kc = -1;
    const char *kk = const_get_resolve(c, k, cgn, &kc);
    if (kk ? !sp_streq(kk, key) : kc >= 0) sees = 0;
    if (!kk) miss = 1;
  }
  if (own) const_get_leaves_end();
  return sees && miss;
}
/* const_get_resolve for the call id: R's mixins come before its superclass
   only where the record proves each ran before the call (no
   ELAB_GAIN_INHERITED left unsettled, or, where the ancestry as a whole is
   not known because code the record cannot follow runs on R, every mixin
   it holds placed before the call: elab_class_mixins_before). Else, where
   the two walks part, the superclass walk's answer is kept: an include
   written after the call has not run when it does. */
const char *const_get_resolve_at(Compiler *c, int id, int rk, const char *cgn, int *cls) {
  const char *k = const_get_resolve(c, rk, cgn, cls);
  if (id < 0 || rk < 0 || rk >= c->nclasses || !cgn || strstr(cgn, "::")) return k;
  int ocls = -1;
  g_cgr_superclass_only = 1;
  const char *ok = const_get_resolve(c, rk, cgn, &ocls);
  g_cgr_superclass_only = 0;
  if (ocls == *cls && (ok == k || (ok && k && sp_streq(ok, k)))) return k;
  if (!(elab_class_unsettled(c, rk, ELAB_GAIN_INHERITED, id, 0) & ELAB_GAIN_INHERITED)) return k;
  /* (nor where the record settles the read on the holder of the ancestors' walk: a module mixed in twice, once in a
     way that may not count, met in every run, lr_const_in_m's pending module) */
  int so = k && *cls < 0 ? elab_const_sure_owner_at(c, rk, cgn, id) : -1;
  const char *sk = so >= 0 && so < c->nclasses ? const_value_owned_key(c, so, cgn) : NULL;
  if (sk && sp_streq(sk, k)) return k;
  if (elab_class_mixins_before(c, rk, id)) return k;
  *cls = ocls;
  return ok;
}
/* The constant `R.const_get(:K)` with a literal name reads (an arm of a
   run-time name's too), or NULL: a class or module K (its class in *cls),
   a K R does not see, or an own-only `const_get(:K, false)` past R's own
   constants (const_get_own_arg: `nil` too, for a program class, IO and File). */
LocalVar *const_get_literal_const(Compiler *c, int id, int *cls) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  *cls = -1;
  if (recv < 0 || argc < 1) return NULL;
  NodeKind k = nt_kind(nt, argv[0]);
  const char *cgn = k == NK_SymbolNode ? nt_str(nt, argv[0], "value") : k == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
  if (!cgn) return NULL;
  if (const_get_io_const(c, recv, argv, argc, cgn)) return NULL;
  int rk = const_get_recv_class_for(c, id, recv, cgn);
  /* const_get(name, false) searches only the receiver's own constants, so an
     inherited one is a NameError, not that constant (#3762) */
  if (const_get_own_arg(c, recv, argv, argc, cgn, rk) && rk != CG_NONE && !const_owned_by_class(c, rk, cgn) &&
      !builtin_io_const_own(c, recv, cgn))
    return NULL;
  int kc = -1;
  /* (a constant only an include that may not run brings: the module's, codegen asks the run) */
  int inherit = argc == 1 || (argc == 2 && nt_kind(nt, argv[1]) == NK_TrueNode);
  int mm = inherit && rk >= 0 && rk < c->nclasses ? class_const_by_may_mixin(c, rk, cgn) : -1;
  const char *key = const_get_resolve_at(c, id, mm >= 0 ? mm : rk, cgn, &kc);
  if (!key && kc >= 0) { *cls = kc; return NULL; }
  if (key && const_get_library_choice(c, rk, cgn, inherit)) return NULL;
  /* a leaf the receiver does not see is a NameError (cg_flat_seen) */
  if (!key && !cg_flat_seen(c, rk, cgn)) return NULL;
  return comp_const(c, key ? key : cgn);
}
/* Does the program know constant N, for `R.const_defined?(:N)` (R's class,
   CG_NONE for none): a constant or class keyed N, a wellknown one, or the
   class R's const_get finds under a qualified key. A named receiver the
   class table lacks still reaches that lookup. */
int const_defined_known(Compiler *c, int rk, const char *cgn) {
  if (cgn && !strncmp(cgn, "::", 2) && reflection_root_const(cgn + 2)) return 1;
  if (comp_const(c, cgn) || comp_class_at_ruby_path(c, cgn) >= 0 ||
      ((rk == CG_NONE || cg_is_untabled(rk)) && comp_class_c_name_exists(c, cgn)) ||
      comp_is_wellknown_const(cgn) || reflection_root_const(cgn))
    return 1;
  int cls = -1;
  if (rk != CG_NONE) const_get_resolve(c, rk, cgn, &cls);
  if (cls >= 0) return 1;
  /* two modules that each own NM key it by their qualified name
     (A__NM, B__NM), so the flat table has no NM: ask R's chain */
  return rk >= 0 && rk < c->nclasses && cgn && !strstr(cgn, "::") && const_seen_by_class(c, rk, cgn);
}
/* The constant slot `R.const_defined?(:N)` finds (R's class, or CG_NONE /
   CG_UNTABLED): the flat N, else the qualified key (A__N) that R's chain
   holds when two modules each own an N. NULL for none. Its set flag says
   whether the write has run. */
static int cpv_own(Compiler *c, int k, const char *nm, const int *cands, int ncands);
static int const_lookup_order_in(Compiler *c, int k, int *out, int cap, int stop_at_root);

static int const_owner_leaf(const Compiler *c, int k, int obj, int bo) {
  const ClassInfo *root = &c->classes[k];
  return !root->nprepended_mods && !root->nincluded_mods &&
      (k == obj || k == bo || root->parent < 0 || root->parent == obj || root->parent == bo);
}

/* Presence is independent of ancestor order. Visit each owner once, even
   when several mixins share a subgraph. Stop at the same Object/BasicObject
   boundaries as cpv_order_in. A true return from visit ends the walk. */
typedef int (*ConstOwnerVisit)(Compiler *, int, const char *, void *);
static int const_walk_owners(Compiler *c, int k, const char *name, ConstOwnerVisit visit, void *ctx) {
  if (k < 0 || k >= c->nclasses) return 0;
  if (visit(c, k, name, ctx)) return 1;
  int obj = comp_core_class(c, CORE_OBJECT), bo = comp_core_class(c, CORE_BASIC_OBJECT);
  if (const_owner_leaf(c, k, obj, bo)) return 0;
  int *owners = sp_xmalloc((size_t)c->nclasses * sizeof *owners);
  char *seen = sp_xcalloc((size_t)c->nclasses, 1);
  int n = 1, done = 0;
  owners[0] = k;
  seen[k] = 1;
  for (int i = 0; i < n; i++) {
    int r = owners[i];
    if (i && visit(c, r, name, ctx)) { done = 1; break; }
    const ClassInfo *ci = &c->classes[r];
    int parent = r != obj && r != bo && !comp_class_is_module(c, ci) ? ci->parent : -1;
    const int *edges[] = { ci->prepended_mods, ci->included_mods, &parent };
    int counts[] = { ci->nprepended_mods, ci->nincluded_mods, 1 };
    for (int j = 0; j < 3; j++) {
      for (int h = 0; h < counts[j]; h++) {
        int m = edges[j][h];
        if (m < 0 || m >= c->nclasses || m == obj || m == bo || seen[m]) continue;
        seen[m] = 1;
        owners[n++] = m;
      }
    }
  }
  free(seen);
  free(owners);
  return done;
}
static int const_owner_has(Compiler *c, int k, const char *name, void *ctx) {
  (void)ctx;
  return const_owned_by_class(c, k, name);
}

enum { CONST_SLOT_AMBIGUOUS = -2 };
/* If the ordered lookup overflows, only a unique slot is conclusive. */
static int const_unique_slot(Compiler *c, int k, const char *name, void *ctx) {
  int *slot = ctx, hit = cpv_own(c, k, name, NULL, 0);
  if (hit < 0) return 0;
  if (*slot >= 0 && *slot != hit) { *slot = CONST_SLOT_AMBIGUOUS; return 1; }
  *slot = hit;
  return 0;
}
/* Only slot selection requires CRuby's lookup order. The receiver's own
   constants win over its prepends, an ancestor's come after them. */
static int const_mro_slot(Compiler *c, int r, const char *cgn, int is_recv) {
  if (r < 0 || r >= c->nclasses) return -1;
  if (const_owner_leaf(c, r, comp_core_class(c, CORE_OBJECT), comp_core_class(c, CORE_BASIC_OBJECT)))
    return cpv_own(c, r, cgn, NULL, 0);
  if (is_recv) {
    int own = cpv_own(c, r, cgn, NULL, 0);
    if (own >= 0) return own;
  }
  int anc[512], nanc = const_lookup_order_in(c, r, anc, 512, 0);
  if (!nanc) {
    int slot = -1;
    const_walk_owners(c, r, cgn, const_unique_slot, &slot);
    return slot;
  }
  for (int i = 0; i < nanc; i++) {
    if (is_recv && anc[i] == r) continue;
    int hit = cpv_own(c, anc[i], cgn, NULL, 0);
    if (hit >= 0) return hit;
  }
  return -1;
}
LocalVar *const_defined_slot(Compiler *c, int rk, const char *cgn) {
  LocalVar *lv = cgn ? comp_const(c, cgn) : NULL;
  if (lv || rk < 0 || rk >= c->nclasses || !cgn || strstr(cgn, "::")) return lv;
  int ix = const_mro_slot(c, rk, cgn, 1);
  /* past the chain, Object's own and what it mixes in, Kernel, and BasicObject
     (const_seen_by_class reads them too): const_lookup_order stops at Object/BasicObject */
  if (ix == -1 && !class_below_object(c, rk)) {
    const int roots[] = { comp_core_class(c, CORE_OBJECT), comp_core_class(c, CORE_KERNEL) };
    for (size_t i = 0; ix == -1 && i < sizeof roots / sizeof roots[0]; i++)
      if (roots[i] >= 0 && roots[i] != rk) ix = const_mro_slot(c, roots[i], cgn, 0);
  }
  int bo = comp_core_class(c, CORE_BASIC_OBJECT);
  if (ix == -1 && bo >= 0 && bo != rk) ix = const_mro_slot(c, bo, cgn, 0);
  return ix >= 0 ? &c->consts[ix] : NULL;
}
/* Does some class or module of the program see constant CGN, a leaf that
   only qualified keys hold (`m.const_defined?(:N)` with m a class value)? */
int const_defined_any_class(Compiler *c, const char *cgn) {
  if (!cgn || strstr(cgn, "::")) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (const_seen_by_class(c, k, cgn)) return 1;
  return 0;
}
/* Is class k one whose constant lookup reaches no Object: a class below
   BasicObject, or BasicObject itself (a program's reopening of it)? */
int class_below_object(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses) return 0;
  if (class_is_blank_slate(c, k)) return 1;
  int bk = comp_builtin_class_named(c, "BasicObject");
  return bk >= 0 && bk == k;
}
/* Does class or module K see constant CGN as `K.const_defined?(CGN)` looks:
   K, its ancestors and the modules they include. (A top-level constant,
   Object's, every class sees: the caller asks that first.) */
int const_seen_by_class(Compiler *c, int k, const char *cgn) {
  int tail[2] = { CG_TAIL_UNASKED, CG_TAIL_UNASKED };
  return const_seen_by_class_tail(c, k, cgn, tail);
}
/* The same, for a caller that asks one name of every class: tail keeps what the end of the lookup holds
   (cg_object_tail_member), one answer for the classes below BasicObject and one for the rest, asked once each.
   Both start CG_TAIL_UNASKED. */
int const_seen_by_class_tail(Compiler *c, int k, const char *cgn, int tail[2]) {
  if (k < 0 || k >= c->nclasses) return 0;
  if (const_walk_owners(c, k, cgn, const_owner_has, NULL)) return 1;
  if (!class_below_object(c, k)) {
    const int roots[] = { comp_core_class(c, CORE_OBJECT), comp_core_class(c, CORE_KERNEL) };
    for (size_t i = 0; i < sizeof roots / sizeof roots[0]; i++)
      if (roots[i] >= 0 && roots[i] != k && const_walk_owners(c, roots[i], cgn, const_owner_has, NULL)) return 1;
  }
  int bo = comp_core_class(c, CORE_BASIC_OBJECT);
  if (bo >= 0 && bo != k && const_walk_owners(c, bo, cgn, const_owner_has, NULL)) return 1;
  int *t = &tail[class_below_object(c, k) != 0];
  if (*t == CG_TAIL_UNASKED) *t = cg_object_tail_member(c, k, cgn);
  return *t >= 0;
}
/* The constant `m::NM` reads when m holds class or module K at run time,
   as an index into c->consts, or -1 when CRuby raises NameError. CRuby
   looks in K's own constants first, then along K's ancestors in their
   order (cpv_order): the modules K prepends, those it includes, then its
   superclass's prepends, the superclass's own constants, and so on. A
   module's own constants come after the modules it prepends. The walk
   stops at Object: a top-level constant is not
   found through another class or module (Object itself reads it:
   const_value_path_top). */
static int cpv_own(Compiler *c, int k, const char *nm, const int *cands, int ncands) {
  int ci = comp_class_owned_const(c, k, nm, cands, ncands);
  if (ci >= 0) return ci;
  const char *key = const_value_owned_key(c, k, nm);
  LocalVar *lv = key ? comp_const(c, key) : NULL;
  return lv ? (int)(lv - c->consts) : -1;
}
/* The lookup order CRuby builds for class or module k, as class-table
   entries in `out` (Object and the classes above it left out). The walk
   follows each include and prepend in the order the class declares them:
   - `include M` puts M and the modules in M's own order right after the
     class. A module that is already anywhere in the class's order is not
     put in again. When it sits after the insertion point and before the
     superclass, the next module goes in after it.
   - `prepend M` puts them ahead of the class's own constants. A module
     that the class already prepends is not put in again. A module only
     the superclass or an include has is put in again.
   The prepends of a class are taken before its includes. A class has two
   entries, as in CRuby: its head (CPV_HEAD, which a superclass's
   prepends come after) and its own constants (CPV_OWN). Answers the
   length, or -1 when the order does not fit in `cap` entries. */
enum { CPV_MOD, CPV_HEAD, CPV_OWN };
typedef struct { int m; char kind; } CpvEnt;
/* Put the modules of `seq` in `L` (length *n), after the entry at `at`.
   `own` is the index of the class's CPV_OWN entry, and its head is at 0.
   Prepend mode (pre) looks only at the entries between the two for a
   module it already has. Answers the new index of the CPV_OWN entry. */
static int cpv_insert(CpvEnt *L, int *n, int cap, int own, int at, const CpvEnt *seq, int nseq, int pre) {
  for (int s = 0; s < nseq; s++) {
    int m = seq[s].m, found = -1, c_seen = 0, super_seen = 0;
    for (int p = 1; p < (pre ? own : *n); p++) {
      if (p == at) c_seen = 1;
      if (L[p].kind == CPV_MOD && L[p].m == m) { found = p; break; }
      if (L[p].kind == CPV_HEAD) super_seen = 1;
    }
    if (pre && at == 0) c_seen = 1;
    if (found >= 0) { if (!super_seen && c_seen) at = found; continue; }
    if (*n >= cap) return -1;
    int pos = at + 1;
    memmove(&L[pos + 1], &L[pos], (size_t)(*n - pos) * sizeof *L);
    L[pos].m = m; L[pos].kind = CPV_MOD;
    (*n)++;
    if (pos <= own) own++;
    at = pos;
  }
  return own;
}
/* (depth: the modules nested in modules; steps: the superclasses;
   stop_at_root: when 0, builds the own+mixin order for Object/BasicObject itself
   without walking into its parent so Object does not skip past Kernel.) */
static int cpv_order_in(Compiler *c, int k, CpvEnt *out, int cap, int depth, int steps, int stop_at_root) {
  if (depth > 16 || steps > 64 || k < 0 || k >= c->nclasses || cap < 2) return -1;
  int obj = comp_core_class(c, CORE_OBJECT), bo = comp_core_class(c, CORE_BASIC_OBJECT);
  if (stop_at_root && (k == obj || k == bo)) return 0;
  const ClassInfo *ci = &c->classes[k];
  int is_class = !comp_class_is_module(c, ci);
  int n = 0, own = 1;
  out[n].m = k; out[n].kind = CPV_HEAD; n++;
  out[n].m = k; out[n].kind = CPV_OWN; n++;
  if (is_class && ci->parent >= 0 && k != obj && k != bo) {
    int pn = cpv_order_in(c, ci->parent, out + n, cap - n, depth, steps + 1, 1);
    if (pn < 0) return -1;
    n += pn;
  }
  CpvEnt *seq = sp_xmalloc(sizeof *seq * (size_t)cap);
  for (int pass = 0; pass < 2 && own >= 0; pass++) {
    int nm = pass == 0 ? ci->nprepended_mods : ci->nincluded_mods;
    const int *mods = pass == 0 ? ci->prepended_mods : ci->included_mods;
    for (int i = 0; i < nm && own >= 0; i++) {
      if (mods[i] == k) continue;
      int ns = cpv_order_in(c, mods[i], seq, cap, depth + 1, 0, 1), nj = 0;
      if (ns < 0) { own = -1; break; }
      /* (a module's order as an include or a prepend reads it: its
         prepends, the module, its includes) */
      for (int j = 0; j < ns; j++)
        if (seq[j].kind != CPV_HEAD) seq[nj].m = seq[j].m, seq[nj++].kind = CPV_MOD;
      own = cpv_insert(out, &n, cap, own, pass == 0 ? 0 : own, seq, nj, pass == 0);
    }
  }
  free(seq);
  return own < 0 ? -1 : n;
}
static int cpv_order(Compiler *c, int k, CpvEnt *out, int cap, int depth, int steps) {
  return cpv_order_in(c, k, out, cap, depth, steps, 1);
}
static int const_lookup_order_in(Compiler *c, int k, int *out, int cap, int stop_at_root) {
  if (k < 0 || k >= c->nclasses || cap <= 0) return 0;
  enum { CAP = 1024 };
  CpvEnt *L = sp_xmalloc(sizeof *L * CAP);
  int n = cpv_order_in(c, k, L, CAP, 0, 0, stop_at_root), m = 0;
  for (int i = 0; i < n; i++) {
    if (L[i].kind == CPV_HEAD) continue;
    if (m == cap) { m = 0; break; }
    out[m++] = L[i].m;
  }
  free(L);
  return m;
}
/* Class or module k's constant lookup order, as class-table entries in
   `out` (k's own first, Object and above left out): cpv_order's own and
   module entries. 0 when k is no class of the table or the order does not
   fit. */
int const_lookup_order(Compiler *c, int k, int *out, int cap) {
  return const_lookup_order_in(c, k, out, cap, 1);
}
static int cpv_walk(Compiler *c, int k, const char *nm, const int *cands, int ncands, int cls) {
  int own = cls ? class_nested_leaf(c, k, nm) : cpv_own(c, k, nm, cands, ncands);
  if (own >= 0) return own;
  enum { CAP = 1024 };
  CpvEnt *L = sp_xmalloc(sizeof *L * CAP);
  int n = cpv_order(c, k, L, CAP, 0, 0), r = -1;
  for (int i = 0; i < n && r < 0; i++) {
    if (L[i].kind == CPV_HEAD || L[i].m == k) continue;
    r = cls ? class_nested_leaf(c, L[i].m, nm) : cpv_own(c, L[i].m, nm, cands, ncands);
  }
  free(L);
  return r;
}
/* Is NM written through a value somewhere (`m::NM = v`, `m::NM ||= v`,
   `m.const_set(:NM, v)` with m not a constant)? Which class then holds NM
   is known only at run time, so no class's chain can be read for it. */
static int cwtv_scan(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  static const NodeKind pw[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                 NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (int i = 0; i < 4; i++)
    NT_FOREACH_KIND(nt, pw[i], w) {
      int t = nt_ref(nt, w, "target");
      const char *on = t >= 0 ? nt_str(nt, t, "name") : NULL;
      int par = t >= 0 ? nt_ref(nt, t, "parent") : -1;
      if (!on || par < 0 || !sp_streq(on, nm)) continue;
      NodeKind pk = nt_kind(nt, par);
      if (!nt_is_const_ref_kind(pk)) return 1;
    }
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !sp_streq(cn, "const_set")) continue;
    int r = nt_ref(nt, call, "receiver");
    NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_NilNode;
    if (nt_is_const_ref_kind(rk)) continue;
    int an; const int *av = nt_call_args(nt, call, &an);
    const char *sn = an >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
    if (!sn || sp_streq(sn, nm)) return 1;
  }
  return 0;
}
/* (kept per name while the node table is the same) */
int const_written_through_value(Compiler *c, const char *nm) {
  if (!nm) return 0;
  const NodeTable *nt = c->nt;
  AnUtilCaches *au = an_util_caches(c);
  if (au->cwtv.ver != nt->version || au->cwtv.edits != nt->edits || au->cwtv.cnt != nt->count) {
    for (int i = 0; i < au->cwtv.memo.n; i++) free((char *)au->cwtv.memo.key[i]);
    anh_free(&au->cwtv.memo); memset(&au->cwtv.memo, 0, sizeof au->cwtv.memo);
    free(au->cwtv.ans); au->cwtv.ans = NULL;
    au->cwtv.ver = nt->version; au->cwtv.edits = nt->edits; au->cwtv.cnt = nt->count;
  }
  int m = anh_find(&au->cwtv.memo, nm);
  if (m >= 0) return au->cwtv.ans[m];
  int r = cwtv_scan(c, nm);
  char *key = sp_xstrdup(nm);
  anh_add(&au->cwtv.memo, key);
  au->cwtv.ans = sp_xrealloc(au->cwtv.ans, (size_t)au->cwtv.memo.cap);
  au->cwtv.ans[au->cwtv.memo.n - 1] = (unsigned char)r;
  return r;
}
int const_path_value_const(Compiler *c, int k, const char *nm, const int *cands, int ncands) {
  if (k < 0 || k >= c->nclasses || !nm) return -1;
  return cpv_walk(c, k, nm, cands, ncands, 0);
}
/* What `m::NM` reads when m holds K, the first holder of NM in K's chain:
   a value constant (its index in c->consts) or a class nested there under
   NM (its class index, *cls set); -1 for none */
int const_path_value_or_class(Compiler *c, int k, const char *nm, const int *cands, int ncands, int *cls) {
  *cls = 0;
  if (k < 0 || k >= c->nclasses || !nm) return -1;
  int v = cpv_own(c, k, nm, cands, ncands);
  if (v >= 0) return v;
  int x = class_nested_leaf(c, k, nm);
  if (x >= 0) { *cls = 1; return x; }
  enum { CAP = 1024 };
  CpvEnt *L = sp_xmalloc(sizeof *L * CAP);
  int n = cpv_order(c, k, L, CAP, 0, 0), r = -1;
  for (int i = 0; i < n && r < 0; i++) {
    if (L[i].kind == CPV_HEAD || L[i].m == k) continue;
    r = cpv_own(c, L[i].m, nm, cands, ncands);
    if (r < 0 && (r = class_nested_leaf(c, L[i].m, nm)) >= 0) *cls = 1;
  }
  free(L);
  return r;
}
/* The value constants NM in K's chain, in the lookup's order, for a read
   whose first holder may not have been written yet: up to the first that
   needs no such test, a class, or one of another stored form. Their
   indexes in c->consts go to out; the count. */
int const_value_chain(Compiler *c, int k, const char *nm, int *out, int cap) {
  if (k < 0 || k >= c->nclasses || !nm || cap < 1) return 0;
  int *cands, ncands = comp_const_tail_cands(c, nm, &cands);
  enum { CAP = 1024 };
  CpvEnt *L = sp_xmalloc(sizeof *L * CAP);
  int n = cpv_order(c, k, L, CAP, 0, 0), m = 0;
  for (int i = -1; i < n && m < cap; i++) {
    if (i >= 0 && (L[i].kind == CPV_HEAD || L[i].m == k)) continue;
    int o = i < 0 ? k : L[i].m, v = cpv_own(c, o, nm, cands, ncands), seen = 0;
    if (v < 0) {
      if (class_nested_leaf(c, o, nm) >= 0) break;
      continue;
    }
    for (int j = 0; j < m; j++) seen |= out[j] == v;
    if (seen) continue;
    out[m++] = v;
    if (!const_has_flag(&c->consts[v])) break;
  }
  free(L);
  free(cands);
  return m;
}
/* The class or module `m::NM` names when m holds K: one nested under NM in
   K's chain, walked as const_path_value_const walks it (-1 for none) */
int const_path_value_class(Compiler *c, int k, const char *nm) {
  if (k < 0 || k >= c->nclasses || !nm) return -1;
  return cpv_walk(c, k, nm, NULL, 0, 1);
}
/* The top-level constant NM that `Object::NM` reads through a value, or
   NULL (none, or a well-known one the compiler reads by itself). The tree
   walk is kept per name while the node table stays the same. */
const LocalVar *const_value_path_top(Compiler *c, const char *nm) {
  if (!nm || comp_is_wellknown_const(nm)) return NULL;
  const NodeTable *nt = c->nt;
  AnUtilCaches *au = an_util_caches(c);
  if (au->cvt.ver != nt->version || au->cvt.edits != nt->edits || au->cvt.cnt != nt->count ||
      au->cvt.nconsts != c->nconsts) {
    for (int i = 0; i < au->cvt.memo.n; i++) free((char *)au->cvt.memo.key[i]);
    anh_free(&au->cvt.memo); memset(&au->cvt.memo, 0, sizeof au->cvt.memo);
    free(au->cvt.ans); au->cvt.ans = NULL;
    au->cvt.ver = nt->version; au->cvt.edits = nt->edits; au->cvt.cnt = nt->count; au->cvt.nconsts = c->nconsts;
  }
  int m = anh_find(&au->cvt.memo, nm);
  if (m >= 0) return au->cvt.ans[m];
  const LocalVar *lv = const_name_resolves_top_level(c, nm) ? comp_const(c, nm) : NULL;
  /* (or one a `class Object` body writes, which is top-level too) */
  int ob = comp_core_class(c, CORE_OBJECT);
  const char *ok = !lv && ob >= 0 ? const_value_owned_key(c, ob, nm) : NULL;
  if (ok) lv = comp_const(c, ok);
  char *key = sp_xstrdup(nm);
  anh_add(&au->cvt.memo, key);
  au->cvt.ans = sp_xrealloc(au->cvt.ans,
                            sizeof(*au->cvt.ans) * (size_t)au->cvt.memo.cap);
  au->cvt.ans[au->cvt.memo.n - 1] = lv;
  return lv;
}
/* `R.const_defined?(:N)` with R's class: N known to the program and seen
   from R. The table is flat, keyed by the leaf, so a constant another class
   holds answered for every receiver (#9876). A receiver the class table
   lacks (a builtin module), a qualified N and a top-level N keep the
   answer the flat table gives. */
/* `BasicObject.const_defined?(:N)`: BasicObject holds only its own name,
   so a builtin's name (Struct, Thread) is not defined there. The receiver
   is no class of the table (CG_UNTABLED) unless the program reopens it,
   so const_defined_from cannot tell it from another builtin. */
int const_defined_basic_object_misses(Compiler *c, int recv, const char *cgn) {
  const NodeTable *nt = c->nt;
  NodeKind k = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  if (k != NK_ConstantReadNode && !(k == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)) return 0;
  const char *rn = nt_str(nt, recv, "name");
  if (!rn || !sp_streq(rn, "BasicObject") || !cgn || sp_streq(cgn, "BasicObject") || strstr(cgn, "::")) return 0;
  /* (its own too where a header wrote one under it, `class BasicObject::Probe`) */
  char own[320];
  snprintf(own, sizeof own, "BasicObject::%s", cgn);
  if (comp_class_at_ruby_path(c, own) >= 0) return 0;
  int bk = comp_builtin_class_named(c, "BasicObject");
  return bk < 0 || !const_seen_by_class(c, bk, cgn);
}
/* `R.const_defined?(N, false)`: is N R's own constant? Object's own are
   also the builtin top-level names CRuby defines at boot (Struct, Errno). */
int const_defined_own(Compiler *c, int rk, const char *cgn) {
  if (const_owned_by_class(c, rk, cgn)) return 1;
  return (rk == CG_OBJECT || rk == comp_core_class(c, CORE_OBJECT)) && reflection_root_const(cgn);
}
int const_defined_from(Compiler *c, int rk, const char *cgn) {
  if (!const_defined_known(c, rk, cgn)) return 0;
  /* a class below BasicObject reaches no Object: not a builtin's name, a
     well-known one or a top-level constant of the program, nor the class's
     own name. BasicObject holds only its own. */
  if (rk >= 0 && rk < c->nclasses && cgn && !strstr(cgn, "::") && class_below_object(c, rk))
    return sp_streq(cgn, "BasicObject") || const_seen_by_class(c, rk, cgn);
  if (!cgn || strstr(cgn, "::") || const_defined_top_level(c, cgn)) return 1;
  /* Object or a builtin the table lacks sees what its ancestors hold (not
     the constant of a module it does not include); another receiver the
     table lacks keeps the flat answer */
  if (rk < 0) return cg_builtin_reaches(cg_recv_builtin_name(rk), "Object") < 0 || cg_flat_seen(c, rk, cgn);
  return const_seen_by_class(c, rk, cgn);
}

void const_defined_presence_free(ConstDefinedPresence *p) {
  free(p->lvs);
  free(p->cls);
  *p = (ConstDefinedPresence){0};
}

static void cdp_add_lv(ConstDefinedPresence *p, const LocalVar *lv) {
  if (!lv || p->always) return;
  if (!const_has_flag(lv)) { p->always = 1; return; }
  for (int i = 0; i < p->nlvs; i++) if (p->lvs[i] == lv) return;
  SP_VEC_ENSURE(p->lvs, p->clvs, p->nlvs + 1, 8);
  p->lvs[p->nlvs++] = lv;
}

static void cdp_add_cls(const Compiler *c, ConstDefinedPresence *p, int ci) {
  if (ci < 0 || ci >= c->nclasses || p->always) return;
  if (!an_class_presence_is_read(c, ci)) { p->always = 1; return; }
  for (int i = 0; i < p->ncls; i++) if (p->cls[i] == ci) return;
  SP_VEC_ENSURE(p->cls, p->ccls, p->ncls + 1, 8);
  p->cls[p->ncls++] = ci;
}

static void cdp_add_owner(Compiler *c, ConstDefinedPresence *p, int k, const char *cgn) {
  if (k < 0 || k >= c->nclasses || p->always) return;
  int nk = class_nested_leaf(c, k, cgn);
  if (nk >= 0) cdp_add_cls(c, p, nk);
  const char *ok = const_value_owned_key(c, k, cgn);
  if (ok) {
    LocalVar *lv = comp_const(c, ok);
    if (lv && lv->type != TY_UNKNOWN) cdp_add_lv(p, lv);
  }
}

static int cdp_visit_owner(Compiler *c, int k, const char *name, void *ctx) {
  ConstDefinedPresence *p = ctx;
  cdp_add_owner(c, p, k, name);
  return p->always;
}
static void cdp_add_chain(Compiler *c, ConstDefinedPresence *p, int k, const char *cgn) {
  if (!p->always) const_walk_owners(c, k, cgn, cdp_visit_owner, p);
}

static void cdp_add_object_own(Compiler *c, ConstDefinedPresence *p, const char *cgn) {
  int obj_ci = comp_core_class(c, CORE_OBJECT);
  if (reflection_root_const(cgn)) { p->always = 1; return; }
  int tci = comp_class_at_ruby_path(c, cgn);
  if (tci >= 0) cdp_add_cls(c, p, tci);
  if (obj_ci >= 0) cdp_add_owner(c, p, obj_ci, cgn);
  if (const_name_resolves_top_level(c, cgn)) {
    LocalVar *lv = comp_const(c, cgn);
    if (lv && lv->type != TY_UNKNOWN) cdp_add_lv(p, lv);
  }
}

/* The class walk and its unordered fallback both stop before Object.
   In a qualified path, finding the leaf on Object stops lookup with a
   negative answer. Keep that boundary even when the write is conditional. */
ConstDefinedLeaf const_defined_qualified_leaf(Compiler *c, int k, const char *leaf, int own) {
  ConstDefinedLeaf p = {0};
  int obj = comp_core_class(c, CORE_OBJECT);
  if (!leaf || (k != CG_OBJECT && (k < 0 || k >= c->nclasses))) return p;
  if (k == CG_OBJECT || k == obj || class_below_object(c, k)) {
    if (own ? const_defined_own(c, k, leaf) : const_defined_from(c, k, leaf)) {
      p.match = const_defined_presence(c, k, leaf, own);
      if (!p.match.nlvs && !p.match.ncls) p.match.always = 1;
    }
    return p;
  }
  if (own) {
    cdp_add_owner(c, &p.match, k, leaf);
    return p;
  }
  cdp_add_chain(c, &p.match, k, leaf);
  if (p.match.always || comp_class_is_module(c, &c->classes[k])) return p;
  cdp_add_object_own(c, &p.shadow, leaf);
  if (p.shadow.always) return p;
  ConstDefinedPresence *tail = p.shadow.nlvs || p.shadow.ncls ? &p.fallback : &p.match;
  if (obj >= 0) {
    const ClassInfo *ci = &c->classes[obj];
    for (int i = 0; i < ci->nprepended_mods; i++) cdp_add_chain(c, tail, ci->prepended_mods[i], leaf);
    for (int i = 0; i < ci->nincluded_mods; i++) cdp_add_chain(c, tail, ci->included_mods[i], leaf);
  }
  for (int i = 0; i < c->ntoplevel_includes; i++)
    cdp_add_chain(c, tail, c->toplevel_includes[i], leaf);
  cdp_add_chain(c, tail, comp_core_class(c, CORE_KERNEL), leaf);
  cdp_add_chain(c, tail, comp_core_class(c, CORE_BASIC_OBJECT), leaf);
  /* A qualified header need not reopen the builtin it names. */
  cdp_add_cls(c, tail, cg_root_member(c, "Kernel", leaf));
  cdp_add_cls(c, tail, cg_root_member(c, "BasicObject", leaf));
  return p;
}

static int cdp_seg_add(const Compiler *c, int ci, int *out, int *n, int cap) {
  if (ci < 0 || ci >= c->nclasses) return 0;
  for (int i = 0; i < *n; i++) if (out[i] == ci) return !an_class_presence_is_read(c, ci);
  if (*n < cap) out[(*n)++] = ci;
  return !an_class_presence_is_read(c, ci);
}

/* Ordered candidate classes for intermediate segment `seg` of a qualified
   const_defined? path starting from `cur` (`own`: inherit == false;
   `first_seg`: leading segment on the receiver, which reaches Object when
   `!own`). Stops once an unconditionally present class is added. Returns -1
   when `cur` cannot be walked via user classes (e.g. untabled builtins). */
int const_defined_seg_candidates(Compiler *c, int cur, const char *seg, int own, int first_seg, int *out, int cap) {
  if (!seg || !*seg || cap <= 0) return -1;
  int n = 0, obj_ci = comp_core_class(c, CORE_OBJECT);
  if (cur == CG_OBJECT || (obj_ci >= 0 && cur == obj_ci)) {
    if (obj_ci >= 0) {
      if (cdp_seg_add(c, class_nested_leaf(c, obj_ci, seg), out, &n, cap)) return n;
      if (!own) {
        for (int j = 0; j < c->classes[obj_ci].nprepended_mods; j++) {
          int anc[256], na = const_lookup_order(c, c->classes[obj_ci].prepended_mods[j], anc, 256);
          for (int i = 0; i < na; i++) if (cdp_seg_add(c, class_nested_leaf(c, anc[i], seg), out, &n, cap)) return n;
        }
        for (int j = 0; j < c->classes[obj_ci].nincluded_mods; j++) {
          int anc[256], na = const_lookup_order(c, c->classes[obj_ci].included_mods[j], anc, 256);
          for (int i = 0; i < na; i++) if (cdp_seg_add(c, class_nested_leaf(c, anc[i], seg), out, &n, cap)) return n;
        }
      }
    }
    if (!own) {
      for (int j = 0; j < c->ntoplevel_includes; j++) {
        int anc[256], na = const_lookup_order(c, c->toplevel_includes[j], anc, 256);
        for (int i = 0; i < na; i++) if (cdp_seg_add(c, class_nested_leaf(c, anc[i], seg), out, &n, cap)) return n;
      }
    }
    cdp_seg_add(c, comp_class_at_ruby_path(c, seg), out, &n, cap);
    return n;
  }
  if (cur >= 0 && cur < c->nclasses) {
    if (own) {
      cdp_seg_add(c, class_nested_leaf(c, cur, seg), out, &n, cap);
      return n;
    }
    int anc[256], na = const_lookup_order(c, cur, anc, 256);
    if (na > 0) {
      for (int i = 0; i < na; i++) if (cdp_seg_add(c, class_nested_leaf(c, anc[i], seg), out, &n, cap)) return n;
    } else {
      for (int j = cur, d = 0; j >= 0 && j < c->nclasses && d < 64; j = c->classes[j].parent, d++)
        if (cdp_seg_add(c, class_nested_leaf(c, j, seg), out, &n, cap)) return n;
    }
    if (first_seg && !class_below_object(c, cur)) {
      if (obj_ci >= 0 && cdp_seg_add(c, class_nested_leaf(c, obj_ci, seg), out, &n, cap)) return n;
      for (int j = 0; j < c->ntoplevel_includes; j++) {
        int tanc[256], tna = const_lookup_order(c, c->toplevel_includes[j], tanc, 256);
        for (int i = 0; i < tna; i++) if (cdp_seg_add(c, class_nested_leaf(c, tanc[i], seg), out, &n, cap)) return n;
      }
      cdp_seg_add(c, comp_class_at_ruby_path(c, seg), out, &n, cap);
    }
    return n;
  }
  return -1;
}

/* Runtime presence flags (`cst_*__set` and `sp_class_present_*`) to check for
   `R.const_defined?(cgn, !own)` when static lookup says R can see cgn. When any
   reachable binding is unconditionally present (a builtin, an unflagged value
   constant, or a class with no presence flag), `always` is set and no runtime
   check is emitted. Caller frees with const_defined_presence_free. */
static ConstDefinedPresence const_defined_presence_in(Compiler *c, int rk, const char *cgn, int own);
ConstDefinedPresence const_defined_presence(Compiler *c, int rk, const char *cgn, int own) {
  ConstDefinedPresence p = const_defined_presence_in(c, rk, cgn, own);
  /* a name no class on the receiver's way holds: Kernel's or BasicObject's,
     which Object's ancestors end every lookup at */
  if (!own && cgn && rk != CG_NONE && !p.always && p.nlvs == 0 && p.ncls == 0) {
    int m = cg_object_tail_member(c, rk, cgn);
    if (m >= 0) cdp_add_cls(c, &p, m);
  }
  return p;
}
static ConstDefinedPresence const_defined_presence_in(Compiler *c, int rk, const char *cgn, int own) {
  ConstDefinedPresence p = {0};
  if (!cgn) { p.always = 1; return p; }
  int obj_ci = comp_core_class(c, CORE_OBJECT);
  if (strstr(cgn, "::")) {
    int tci = -1;
    const char *key = const_get_resolve(c, rk, cgn, &tci);
    if (key) cdp_add_lv(&p, comp_const(c, key));
    else if (tci >= 0) cdp_add_cls(c, &p, tci);
    else {
      LocalVar *lv = const_defined_slot(c, rk, cgn);
      if (lv) cdp_add_lv(&p, lv);
    }
    return p;
  }
  /* a builtin receiver's own class (`class String::Helper`), present once its header has run */
  { const char *rb = rk == CG_NONE ? NULL : rk < 0 ? cg_recv_builtin_name(rk) :
                     rk < c->nclasses && c->classes[rk].is_builtin_const ? c->classes[rk].name : NULL;
    int m = rb ? cg_builtin_member(c, rb, cgn) : -1;
    if (m >= 0) { cdp_add_cls(c, &p, m); if (own || p.always) return p; } }
  if (own && rk != CG_NONE) {
    if (rk == CG_OBJECT || (obj_ci >= 0 && rk == obj_ci)) {
      cdp_add_object_own(c, &p, cgn);
      return p;
    }
    if (rk >= 0) {
      cdp_add_owner(c, &p, rk, cgn);
      return p;
    }
  }
  /* The ordered walk stops before the roots. BasicObject and its mixins
     are visible even to blank-slate classes that do not reach Object. */
  int bo = comp_core_class(c, CORE_BASIC_OBJECT);
  if (rk >= 0 && rk < c->nclasses) {
    cdp_add_chain(c, &p, rk, cgn);
    if (p.always) return p;
    if (class_below_object(c, rk)) {
      if (bo != rk) cdp_add_chain(c, &p, bo, cgn);
      return p;
    }
  }
  if (reflection_root_const(cgn) || comp_is_wellknown_const(cgn)) { p.always = 1; return p; }
  for (int i = 0; i < c->ntoplevel_includes && !p.always; i++)
    cdp_add_chain(c, &p, c->toplevel_includes[i], cgn);
  const int roots[] = { obj_ci, comp_core_class(c, CORE_KERNEL), bo };
  for (size_t i = 0; i < sizeof roots / sizeof roots[0] && !p.always; i++)
    if (roots[i] != rk) cdp_add_chain(c, &p, roots[i], cgn);
  if (rk < CG_UNTABLED && !p.always) {
    const char *rb = cg_recv_builtin_name(rk);
    for (int k = 0; k < c->nclasses && !p.always; k++) {
      const char *kn = c->classes[k].name;
      if (!kn || !(is_builtin_reopen(kn) || is_object_root(kn) || is_builtin_module_const_name(kn))) continue;
      if (!cg_builtin_reaches(rb, kn)) continue;
      cdp_add_chain(c, &p, k, cgn);
    }
  }
  if (!p.always) {
    int tci = comp_class_at_ruby_path(c, cgn);
    if (tci >= 0) cdp_add_cls(c, &p, tci);
    if (const_name_resolves_top_level(c, cgn)) {
      LocalVar *lv = comp_const(c, cgn);
      if (lv && lv->type != TY_UNKNOWN) cdp_add_lv(&p, lv);
    }
  }
  if (!p.always && p.nlvs == 0 && p.ncls == 0) {
    int fci = -1;
    const char *fkey = const_get_resolve(c, rk, cgn, &fci);
    if (fkey) cdp_add_lv(&p, comp_const(c, fkey));
    else if (fci >= 0) cdp_add_cls(c, &p, fci);
    else {
      LocalVar *lv = const_defined_slot(c, rk, cgn);
      if (lv) cdp_add_lv(&p, lv);
    }
  }
  return p;
}

/* Does this receiver denote a Hash built by a blockless `Hash.new` (or an
   empty Hash literal)? Such a hash carries no default block. Traces a local's
   writes the way hash_new_default_arg does (#3568). */
static VoAction hash_new_blockless_node(VoWalk *w, int node, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_hash_kind(k)) return VO_STOP_1;
  if (k == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, node, "name");
    Scope *sc = vn ? comp_scope_of(c, node) : NULL;
    LocalVar *lv = sc ? scope_local(sc, vn) : NULL;
    if (!sc || !lv || lv->is_param || lv->is_block_param || lv->is_cell || lv->maybe_unset) return VO_STOP_0;
    int si = (int)(sc - c->scopes);
    if (lv->owner != si || sc->has_env_child) return VO_STOP_0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(si, vn), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int found = 0, ok = 1;
    for (int wi = comp_lvw_first_sc(c, si, vn); wi >= 0; wi = comp_lvw_next_sc(c, wi)) {
      const char *wn = nt_str(nt, wi, "name");
      if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, wi) != sc) continue;
      if (nt_kind(nt, wi) != NK_LocalVariableWriteNode) { ok = 0; break; }
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) { ok = 0; break; }
      found = 1;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, ok && found) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    if (!nm || !sp_streq(nm, "new")) return VO_STOP_0;
    int cr = nt_ref(nt, node, "receiver");
    if (cr < 0 || nt_kind(nt, cr) != NK_ConstantReadNode) return VO_STOP_0;
    const char *cn = nt_str(nt, cr, "name");
    if (!cn || !sp_streq(cn, "Hash")) return VO_STOP_0;
    return nt_ref(nt, node, "block") < 0 ? VO_STOP_1 : VO_STOP_0;
  }
  /* Follow VP joins / plain writes only inside a local's RHS (depth > 0), never
     at the top-level receiver: codegen_call_hash.c folds `recv.default_proc`
     without emitting `recv`, so folding an inline conditional/sequence receiver
     would drop its side effects. */
  if (depth > 0) {
    if (k == NK_LocalVariableWriteNode) {
      int val = nt_ref(nt, node, "value");
      return (val >= 0 && vo_walk_node(w, val, depth + 1)) ? VO_STOP_1 : VO_STOP_0;
    }
    if (k == NK_ParenthesesNode || k == NK_StatementsNode || k == NK_ElseNode ||
        k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode ||
        k == NK_CaseMatchNode || k == NK_BeginNode || k == NK_RescueModifierNode ||
        k == NK_AndNode || k == NK_OrNode)
      return VO_CONT;
  }
  return VO_STOP_0;
}

int hash_new_blockless(Compiler *c, int recv) {
  if (recv < 0 || nt_kind(c->nt, recv) == NK_NONE) return 0;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT,
    .max_depth = 16,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = hash_new_blockless_node,
    .on_vp_special = vo_special_none
  };
  return vo_walk_run(c, &cfg, recv, c);
}

int struct_member_idx(Compiler *c, ClassInfo *sc, int keynode) {
  const NodeTable *nt = c->nt;
  NodeKind kk = nt_kind(nt, keynode);
  if (kk == NK_NONE) return -1;
  if (nt_is_str_or_sym_kind(kk)) {
    const char *kn = kk == NK_SymbolNode ? nt_str(nt, keynode, "value")
                                                 : nt_str(nt, keynode, "content");
    if (!kn) return -1;
    const char *ivn = ivar_name_of(kn);
    int iv = comp_member_index(sc, ivn);
    return iv;  /* ivar order == member order */
  }
  if (kk == NK_IntegerNode) {
    /* Named reads record the owner through comp_member_index. */
    IMEMO_DEP_CLASS(sc->idx);
    long long idx = nt_int(nt, keynode, "value", INT_MIN);
    if (idx < 0) idx += sc->nmembers;   /* negative counts from the last member */
    if (idx >= 0 && idx < sc->nmembers) return idx;
  }
  return -1;
}
int struct_dig_member(Compiler *c, ClassInfo **owner, const int *keys, int count, int *path) {
  ClassInfo *cur = *owner;
  for (int i = 0; i < count; i++) {
    int m = struct_member_idx(c, cur, keys[i]);
    if (m < 0) return -1;
    if (path) path[i] = m;
    if (i + 1 == count) { *owner = cur; return m; }
    TyKind t = cur->ivar_types[m];
    if (!ty_is_object(t) || nil_fact_ivar(c, (int)(cur - c->classes), cur->ivars[m])) return -1;
    cur = &c->classes[ty_object_class(t)];
    if (!cur->is_struct || cur->is_data || cplan_has_method(c, -1, ty_object_class(t), "dig", 0)) return -1;
  }
  return -1;
}
/* The member a Float literal offset names: it is cut to the Integer it
   converts to, as CRuby's does. -1 for anything else. Only the `[]=` rewrite
   asks, so that the member's type unifies with the stored value. */
int struct_member_idx_float(Compiler *c, ClassInfo *sc, int keynode) {
  const NodeTable *nt = c->nt;
  NodeKind kk = nt_kind(nt, keynode);
  if (kk != NK_FloatNode) return -1;
  const char *txt = nt_content(nt, keynode);
  double fv = txt ? strtod(txt, NULL) : 1e18;
  if (!(fv > -1e9 && fv < 1e9)) return -1;
  int idx = (int)fv;
  if (idx < 0) idx += sc->nmembers;
  return idx >= 0 && idx < sc->nmembers ? idx : -1;
}
/* Whether index argument `n` is a Range (`a[1..2]`, `a[r]`): the call
   reads or stores a slice, not one element. */
int an_range_index(Compiler *c, int n) {
  return n >= 0 && (nt_kind(c->nt, nt_paren_single(c->nt, n)) == NK_RangeNode || infer_type(c, n) == TY_RANGE);
}
/* Is node n in a `def self.m` written in its class: a class method whose
   self is that class (or a subclass), not a module method an `extend`
   copied in, which a macro may run from a class body. */
int an_in_def_self(Compiler *c, int n) {
  Scope *ss = comp_scope_of(c, n);
  if (!ss || !ss->is_cmethod || ss->class_id < 0 || ss->def_node < 0) return 0;
  int r = nt_ref(c->nt, ss->def_node, "receiver");
  return r >= 0 && nt_kind(c->nt, r) == NK_SelfNode;
}

static int statements_last(const NodeTable *nt, int body) {
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return -1;
  int n = 0; const int *bb = nt_arr(nt, body, "body", &n);
  return n > 0 ? bb[n - 1] : -1;
}
int scope_body_last(Compiler *c, int mi) {
  return statements_last(c->nt, c->scopes[mi].body);
}
/* The node whose value a scope's body answers: its last statement, or the
   begin that is the body of a def with a rescue of its own; -1 if none. */
int scope_body_value(Compiler *c, int mi) {
  int last = scope_body_last(c, mi), body = c->scopes[mi].body;
  return last < 0 && body >= 0 && nt_kind(c->nt, body) == NK_BeginNode ? body : last;
}
int is_blk_param_call(Compiler *c, int node, int mi) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  if (!nm || !is_call_alias(nm)) return 0;
  /* (a redefined Proc#call, `[]` or `===` answers in its own type, not the block's) */
  if (comp_proc_method_redefined(c, nm)) return 0;
  int recv = nt_ref(nt, node, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, recv, "name");
  const char *bp = c->scopes[mi].blk_param;
  return rn && bp && bp[0] && sp_streq(rn, bp);
}
/* A yield, or the call of its method's own `&blk` (`blk.call`, the explicit
   form of yield): its value is what the site's block answers. */
int is_yield_or_blk_param_call(Compiler *c, int node) {
  if (node < 0) return 0;
  if (nt_kind(c->nt, node) == NK_YieldNode) return 1;
  Scope *s = comp_scope_of(c, node);
  int mi = s ? (int)(s - c->scopes) : -1;
  return mi > 0 && is_blk_param_call(c, node, mi);
}
/* Is the `return` written in a lambda (`-> { return 1 }`, `lambda { return 1 }`)?
   It leaves the lambda, not the method the lambda is written in. */
int return_in_lambda(Compiler *c, int rid) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int n = par[rid]; n >= 0; n = par[n]) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_DefNode) return 0;
    if (k == NK_LambdaNode) return 1;
    if (k == NK_BlockNode && par[n] >= 0 && nt_kind(nt, par[n]) == NK_CallNode) {
      const char *cn = nt_str(nt, par[n], "name");
      if (cn && is_lambda_constructor(cn) && nt_ref(nt, par[n], "receiver") < 0) return 1;
    }
  }
  return 0;
}
/* Does any node under `root`, other than the subtree rooted at `skip` (-1:
   none), carry a ReturnNode? A def, class or module is a boundary, its
   return leaves it; a block or a lambda is not. Used to reject a method with
   more than one return shape, and a block body a `return` may decide. */
static NtWalkAction subtree_has_return_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  if (id == *(const int *)ud) return NT_WALK_SKIP;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ReturnNode) return NT_WALK_STOP;
  if (nt_is_class_mod_def_kind(k)) return NT_WALK_SKIP;
  return NT_WALK_CONTINUE;
}
int subtree_has_return(const NodeTable *nt, int root, int skip) {
  return nt_walk_preorder(nt, root, subtree_has_return_cb, &skip);
}
/* Is node `a` written before node `b`? By the place the parser stamped on
   them (a line and a column of one file), which the nodes a desugar clones
   keep: their ids come after those of every statement of the method. Where a
   node has none, by id. */
static int written_before(const NodeTable *nt, int a, int b) {
  long long fa = nt_int(nt, a, "node_file", -1), fb = nt_int(nt, b, "node_file", -1);
  long long la = nt_int(nt, a, "node_line", 0), lb = nt_int(nt, b, "node_line", 0);
  if (la > 0 && lb > 0 && fa == fb) {
    long long ca = nt_int(nt, a, "node_col", 0), cb = nt_int(nt, b, "node_col", 0);
    if (la != lb) return la < lb;
    if (ca != cb) return ca < cb;
  }
  return a < b;
}
/* Is there a `return` of scope `si` other than `guard_ret`, written before it
   (an early `return 0 if @a.nil?` before `return to_enum(:m) unless
   block_given?`)? The guard then does not stop every blockless call. */
int return_before(Compiler *c, int si, int guard_ret) {
  NT_FOREACH_KIND(c->nt, NK_ReturnNode, rid)
    if (rid != guard_ret && c->nscope[rid] == si && written_before(c->nt, rid, guard_ret) &&
        !return_in_lambda(c, rid)) return 1;
  return 0;
}
/* Is `node` an instance_eval / instance_exec that hands the method's own
   block on (`instance_exec(*args, &block)`) as the value the method falls off
   its end with? The inlined method answers the value that block has at each
   call site, as a tail `yield` does. */
int ie_forwards_block_tail(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  if (!nm || !is_instance_eval_family(nm)) return 0;
  int blk = nt_ref(nt, node, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode || !call_forwards_own_block(c, node)) return 0;
  /* (a site that binds its receiver to the Proc at run time splices no
     block: the method answers what its one function returns, boxed) */
  if (nt_pass_flag(nt, node, NT_PF_IE_USITE)) return 0;
  /* on self, or on a receiver of one known class, whose self the block takes
     (a boxed receiver is dispatched by class at run time: the block's value
     there is that of each class's body) */
  int recv = nt_ref(nt, node, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode && !ty_is_object(infer_type(c, recv))) return 0;
  Scope *sc = comp_scope_of(c, node);
  return sc && node_is_scope_tail(c, (int)(sc - c->scopes), node);
}
/* set by yield_value_diverges to make yield_value_type unify all call sites
   (rather than take the first concrete one) for divergence detection */
int an_ie_class_id = -1;
int an_ie_usite_ver;
typedef struct { Compiler *c; TyKind result; int nil; } ScanBreakCtx;
static int scan_break_type_cb(const NodeTable *nt, int id, void *ud) {
  ScanBreakCtx *u = ud;
  int argc;
  const int *args = nt_call_args(nt, id, &argc);
  TyKind t = TY_NIL;
  if (argc > 1 || (argc == 1 && nt_kind(nt, args[0]) == NK_SplatNode)) t = TY_POLY_ARRAY;
  else if (argc) t = yield_node_diverges(u->c, args[0]) ? TY_POLY : an_jump_value_ty(u->c, args[0]);
  if (t == TY_NIL) u->nil = 1;
  u->result = ty_unify(u->result, t);
  return 0;
}

TyKind scan_break_type(Compiler *c, int body) {
  ScanBreakCtx u = { c, TY_UNKNOWN, 0 };
  vp_each_jump(c->nt, body, VJ_BREAK, scan_break_type_cb, &u);
  /* Kernel#loop's scalar result has no nil flag. Keep nil distinct
     from zero when the loop also has a numeric exit. */
  return u.nil && ty_is_int_or_float(u.result) ? TY_POLY : u.result;
}
TyKind scan_throw_type(Compiler *c, const char *tag) {
  /* Program-wide: a throw can reach its catch through any number of method
     frames, so the catch's value type must unify with every throw that can
     target it. A literal tag on both sides that differs is provably
     unreachable; a non-literal tag on either side always participates.
     The throws are the calls named throw, in node order as the kind walk
     met them: each catch's inference walked every call of the program. */
  const NodeTable *nt = c->nt;
  TyKind result = TY_UNKNOWN;
  for (int id = an_calls_named_first(c, "throw"); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "throw") || nt_ref(nt, id, "receiver") >= 0) continue;
    int vargc; const int *vargs = nt_call_args(nt, id, &vargc);
    if (vargc < 1) continue;
    NodeKind tk = nt_kind(nt, vargs[0]);
    const char *tnm = NULL;
    if (tk == NK_SymbolNode) tnm = nt_str(nt, vargs[0], "value");
    else if (tk == NK_StringNode) tnm = nt_str(nt, vargs[0], "unescaped");
    if (tag && tnm && !sp_streq(tnm, tag)) continue;
    TyKind t = vargc < 2 ? TY_NIL : yield_node_diverges(c, vargs[1]) ? TY_POLY : an_jump_value_ty(c, vargs[1]);
    if (t != TY_UNKNOWN) result = ty_unify(result, t);
  }
  return result;
}
/* Call sites that pass a block (an explicit block node, or a `...` forward that
   carries one implicitly), cached per node table. yield_value_type scans for
   these once per method during the fixpoint; without the index that is
   O(methods * nodes * iterations). The structural shape is stable across the
   pass; the callee resolution below still runs fresh. */
static int yvt_call_forwards_block(const NodeTable *nt, int cid) {
  int an; const int *av = nt_call_args(nt, cid, &an);
  return nt_argv_only_forwarding(nt, av, an);
}
static void yvt_tg_build(Compiler *c);
/* Could block-passing call site `cid` reach method `mi` at all? A callee is
   found by name: the call's own name, that name through an `alias`, or `new`
   for `initialize` (yvt_callee_index). So a call whose name is none of those
   cannot, and the resolution -- a receiver type inference per call -- is
   skipped for it. Every yielding method used to resolve every block call in
   the program, methods x calls per round (#4847). An aliased name, and every
   entry yvt_it_init lists for a prepend shadow (named `__prep N m`, reached
   by calls of m), are left to the full resolution. */
/* the names are copies of their own: an alias table's string is replaced
   when the alias settles (settle_mixin_aliases), and a node's when a
   desugar renames it, neither of which rebuilds this index */
static const char *yvt_tg_own(YvtIndex *y, const char *s) {
  SP_VEC_ENSURE(y->tg_owned, y->tg_ocap, y->tg_nowned + 1, 64);
  char *cp = sp_xstrdup(s);
  y->tg_owned[y->tg_nowned++] = cp;
  return cp;
}
static int yvt_name_is_alias(Compiler *c, const char *cn) {
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++)
      if (c->classes[k].alias_new[i] && sp_streq(c->classes[k].alias_new[i], cn)) return 1;
  return 0;
}
static int yvt_may_reach(Compiler *c, int ii, int mi) {
  const YvtIndex *y = c->yvt;
  const char *mn = c->scopes[mi].name;
  const char *cn = nt_str(c->nt, y->ids[ii], "name");
  if (!mn || !cn) return 1;
  if (sp_streq(cn, mn)) return 1;
  if (sp_streq(cn, "new") && sp_streq(mn, "initialize")) return 1;
  if (c->scopes[mi].shadow == SHADOW_PREP) return 1;
  return y->alias_name && y->alias_name[ii];
}
/* A method name's key in YvtIndex.sup_key: its hash, a proc-form clone's
   "#pf" left off (a clone's super asks for the plain name); never 0 */
static unsigned yvt_name_key(const char *name) {
  size_t n = strlen(name);
  if (n > 3 && strcmp(name + n - 3, "#pf") == 0) n -= 3;
  return sp_strnhash(name, (unsigned)n) | 1;
}
/* The key of the name the super in method scope cs asks for, 0 when a
   method of any other name may be what it reaches: a name some alias
   stands for, a name other than the one its method is known by, or a
   method with a prepend chain, whose next method is a hidden copy. */
static unsigned yvt_sup_name_key(Compiler *c, Scope *cs) {
  const char *dn = comp_scope_def_name(c, cs);
  if (!dn || !sp_streq(dn, comp_scope_user_name(cs)) || comp_super_shadow(c, comp_super_site(c, cs)) || yvt_name_is_alias(c, dn)) return 0;
  return yvt_name_key(dn);
}
static void yvt_build(Compiler *c) {
  YvtIndex *y = c->yvt;
  const NodeTable *nt = c->nt;
  int n = nt->count;
  free(y->ids); free(y->sup_ids); free(y->alias_name); free(y->fwd); free(y->sup_key);
  free(y->sup_head); free(y->sup_tail); free(y->sup_at); free(y->sup_next); free(y->sup_depth);
  y->sup_head = y->sup_tail = y->sup_at = y->sup_next = NULL;
  y->sup_depth = NULL;
  y->sup_key = NULL;
  y->alias_name = NULL; y->fwd = NULL;
  y->ids = sp_xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int));
  y->sup_ids = sp_xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int));
  y->n = 0; y->sup_n = 0;
  y->nt = nt; y->ntc = n;
  if (!y->ids || !y->sup_ids) return;
  for (int cid = 0; cid < n; cid++) {
    NodeKind ck = nt_kind(nt, cid);
    if (ck == NK_NONE) continue;
    /* a `super` reaching a yielding parent is a call site of that parent: the
       block that arrives is the child's own */
    if (nt_is_super_kind(ck)) {
      y->sup_ids[y->sup_n++] = cid;
      continue;
    }
    if (ck != NK_CallNode) continue;
    if (nt_ref(nt, cid, "block") < 0 && !yvt_call_forwards_block(nt, cid)) continue;
    y->ids[y->n++] = cid;
  }
  /* the name each super asks for, so that a yielding method resolves the
     supers that can reach its name, not every super of the program */
  y->sup_key = sp_xcalloc((size_t)(y->sup_n > 0 ? y->sup_n : 1),
                          sizeof(unsigned));
  for (int ii = 0; ii < y->sup_n; ii++) {
    Scope *cs = comp_scope_of(c, y->sup_ids[ii]);
    if (cs && cs->class_id >= 0 && cs->name) y->sup_key[ii] = yvt_sup_name_key(c, cs);
  }
  /* the forward test is structural, and was re-run for every entry of this
     list once per yielding method: 7% of a 16K-line analysis (#4847) */
  y->fwd = sp_xmalloc((size_t)(y->n > 0 ? y->n : 1));
  if (y->fwd)
    for (int ii = 0; ii < y->n; ii++) y->fwd[ii] = (unsigned char)yvt_call_forwards_block(nt, y->ids[ii]);
  y->alias_name = sp_xmalloc((size_t)(y->n > 0 ? y->n : 1));
  if (y->alias_name)
    for (int ii = 0; ii < y->n; ii++) {
      const char *cn = nt_str(nt, y->ids[ii], "name");
      y->alias_name[ii] = cn ? (unsigned char)yvt_name_is_alias(c, cn) : 1;
    }
  /* The entries by call name, each chain ascending, and the ones any method
     may be reached by (no name, or an alias). A yielding method walked every
     entry to find those of its own name, per ask: (yielding methods x block
     calls), quadratic in a program of many same-shaped classes. */
  free(y->nm_head); free(y->nm_next); free(y->always);
  y->nb = y->n > 0 ? y->n : 1;
  y->nm_head = sp_xmalloc(sizeof(int) * (size_t)y->nb);
  y->nm_next = sp_xmalloc(sizeof(int) * (size_t)(y->n > 0 ? y->n : 1));
  y->always = sp_xmalloc(sizeof(int) * (size_t)(y->n > 0 ? y->n : 1));
  y->always_n = 0;
  for (int b = 0; b < y->nb; b++) y->nm_head[b] = -1;
  for (int ii = y->n - 1; ii >= 0; ii--) {
    const char *cn = nt_str(nt, y->ids[ii], "name");
    y->nm_next[ii] = -1;
    if (!cn) continue;
    int b = (int)(sp_strhash(cn) % (unsigned)y->nb);
    y->nm_next[ii] = y->nm_head[b]; y->nm_head[b] = ii;
  }
  for (int ii = 0; ii < y->n; ii++)
    if (!nt_str(nt, y->ids[ii], "name")) y->always[y->always_n++] = ii;
  yvt_tg_build(c);
}
/* The alias-named entries, by the names their alias may stand for: the
   alias tables' edges (new -> old, every class's, as the chain resolution
   hops them) followed from the entry's name to every name they reach. Such
   an entry was on the always-list, walked by every yielding method per
   ask; on a Rails program most block calls are named like some alias
   (each, map, call ...), so the list was most of the entries, and walking
   it was 12% of a sampled window. An entry named like an alias of no
   method's name resolves to that method along no path: the lookup matches
   names, and only an alias edge changes the name it matches. */
static void yvt_tg_build(Compiler *c) {
  YvtIndex *yv = c->yvt;
  anh_free(&yv->tg_names); memset(&yv->tg_names, 0, sizeof yv->tg_names);
  for (int i = 0; i < yv->tg_nowned; i++) free(yv->tg_owned[i]);
  yv->tg_nowned = 0;
  free(yv->tg_off); free(yv->tg_ii); yv->tg_off = NULL; yv->tg_ii = NULL; yv->tg_nn = 0;
  const NodeTable *nt = c->nt;
  /* the edges, chained by their new name */
  ANameHash en; memset(&en, 0, sizeof en);
  int *ehead = NULL, *enext = NULL, ne = 0, ecap = 0, hcap = 0;
  const char **eold = NULL;
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++) {
      const char *a = c->classes[k].alias_new[i], *o = c->classes[k].alias_old[i];
      if (!a || !o) continue;
      int e = anh_find(&en, a);
      if (e < 0) { anh_add(&en, a); e = anh_find(&en, a); }
      if (e >= hcap) {
        int nc = e + 64;
        ehead = sp_xrealloc(ehead, sizeof(int) * (size_t)nc);
        for (int j = hcap; j < nc; j++) ehead[j] = -1;
        hcap = nc;
      }
      if (ne == ecap) {
        ecap = ecap ? ecap * 2 : 64;
        enext = sp_xrealloc(enext, sizeof(int) * (size_t)ecap);
        eold = sp_xrealloc(eold, sizeof(const char *) * (size_t)ecap);
      }
      enext[ne] = ehead[e]; eold[ne] = o; ehead[e] = ne; ne++;
    }
  /* each alias-named call name's closure, once: the target name ids it
     reaches (its own name excluded: that chain the entry is on already) */
  ANameHash yn; memset(&yn, 0, sizeof yn);
  int *yoff = NULL, *ylen = NULL, ycap = 0, *tpool = NULL, tn = 0, tcap = 0;
  int *pair_t = NULL, *pair_ii = NULL, np = 0, pcap = 0;
  for (int ii = 0; ii < yv->n; ii++) {
    if (!yv->alias_name || !yv->alias_name[ii]) continue;
    const char *cn = nt_str(nt, yv->ids[ii], "name");
    if (!cn) continue;
    int y = anh_find(&yn, cn);
    if (y < 0) {
      anh_add(&yn, cn); y = anh_find(&yn, cn);
      if (y >= ycap) {
        int nc = y + 64;
        yoff = sp_xrealloc(yoff, sizeof(int) * (size_t)nc);
        ylen = sp_xrealloc(ylen, sizeof(int) * (size_t)nc);
        ycap = nc;
      }
      yoff[y] = tn; ylen[y] = 0;
      /* breadth-first over the edges; `seen` holds the names reached */
      ANameHash seen; memset(&seen, 0, sizeof seen);
      const char **q = NULL; int qn = 0, qcap = 0, qh = 0;
      anh_add(&seen, cn);
      q = sp_xrealloc(q, sizeof(const char *) * 16); qcap = 16; q[qn++] = cn;
      while (qh < qn) {
        const char *nm = q[qh++];
        int e = anh_find(&en, nm);
        for (int j = e >= 0 ? ehead[e] : -1; j >= 0; j = enext[j]) {
          if (anh_has(&seen, eold[j])) continue;
          anh_add(&seen, eold[j]);
          if (qn == qcap) { qcap *= 2; q = sp_xrealloc(q,
                                                       sizeof(const char *) * (size_t)qcap); }
          q[qn++] = eold[j];
          int t = anh_find(&yv->tg_names, eold[j]);
          if (t < 0) { const char *own = yvt_tg_own(yv, eold[j]); anh_add(&yv->tg_names, own); t = anh_find(&yv->tg_names, own); }
          if (t >= yv->tg_nn) yv->tg_nn = t + 1;
          SP_VEC_ENSURE(tpool, tcap, tn + 1, 64);
          tpool[tn++] = t; ylen[y]++;
        }
      }
      free(q); anh_free(&seen);
    }
    for (int j = 0; j < ylen[y]; j++) {
      if (np == pcap) {
        pcap = pcap ? pcap * 2 : 256;
        pair_t = sp_xrealloc(pair_t, sizeof(int) * (size_t)pcap);
        pair_ii = sp_xrealloc(pair_ii, sizeof(int) * (size_t)pcap);
      }
      pair_t[np] = tpool[yoff[y] + j]; pair_ii[np] = ii; np++;
    }
  }
  /* the pairs by target name, each name's entries ascending (they were
     met ascending): counting sort */
  yv->tg_off = sp_xcalloc((size_t)yv->tg_nn + 1, sizeof(int));
  yv->tg_ii = sp_xmalloc(sizeof(int) * (size_t)(np > 0 ? np : 1));
  for (int p = 0; p < np; p++) yv->tg_off[pair_t[p] + 1]++;
  for (int t = 0; t < yv->tg_nn; t++) yv->tg_off[t + 1] += yv->tg_off[t];
  int *fill = sp_xmalloc(sizeof(int) * (size_t)(yv->tg_nn > 0 ? yv->tg_nn : 1));
  for (int t = 0; t < yv->tg_nn; t++) fill[t] = yv->tg_off[t];
  for (int p = 0; p < np; p++) yv->tg_ii[fill[pair_t[p]]++] = pair_ii[p];
  free(fill); free(pair_t); free(pair_ii); free(tpool); free(yoff); free(ylen); anh_free(&yn);
  free(ehead); free(enext); free(eold); anh_free(&en);
}
/* The entries that may reach `mi`, ascending: its name's chain, `new`'s for
   an initialize, the alias-named entries whose alias may stand for its
   name, and the always-list, merged. A prepend shadow (`__prep N m`) is
   reached by its own name and by m, so it takes the entries of both, and of
   m without a proc-form clone's "#pf". It took every entry: one `try` a
   prepend shadows walked the 38,000 block calls of a large program at each
   ask, most of the analysis after the fixpoint. A method with no name takes
   every entry. */
/* The index, built (again) when the node table is not the one it was built
   from, or has grown since */
static YvtIndex *yvt_get(Compiler *c) {
  if (!c->yvt) {
    c->yvt = sp_xcalloc(1, sizeof *c->yvt);
    c->yvt->ntc = -1;
  }
  const NodeTable *nt = c->nt;
  if (c->yvt->nt != nt || c->yvt->ntc != nt->count) yvt_build(c);
  return c->yvt;
}
void yvt_free(Compiler *c) {
  YvtIndex *y = c->yvt;
  if (!y) return;
  free(y->ids); free(y->sup_ids); free(y->sup_key); free(y->alias_name); free(y->fwd);
  free(y->sup_head); free(y->sup_tail); free(y->sup_at); free(y->sup_next); free(y->sup_depth);
  free(y->nm_head); free(y->nm_next); free(y->always);
  anh_free(&y->tg_names);
  for (int i = 0; i < y->tg_nowned; i++) free(y->tg_owned[i]);
  free(y->tg_owned); free(y->tg_off); free(y->tg_ii);
  free(y);
  c->yvt = NULL;
}
enum { YVT_IT_NAMES = 4 };   /* the scope's name, m, m less its "#pf", and `new` */
typedef struct { const YvtIndex *y; int s[YVT_IT_NAMES], tp[YVT_IT_NAMES], te[YVT_IT_NAMES]; int nn; int ai; int all; int next_all; int last; } YvtIt;
/* Add the entries named `name`, and with `aliases` those whose alias may stand for it */
static void yvt_it_name(YvtIt *it, const char *name, int aliases) {
  const YvtIndex *y = it->y;
  int k = it->nn++;
  it->s[k] = y->nm_head[sp_strhash(name) % (unsigned)y->nb];
  it->tp[k] = it->te[k] = 0;
  int t = aliases && y->tg_off ? anh_find(&y->tg_names, name) : -1;
  if (t >= 0 && t < y->tg_nn) { it->tp[k] = y->tg_off[t]; it->te[k] = y->tg_off[t + 1]; }
}
static void yvt_it_init(Compiler *c, YvtIt *it, int mi) {
  const YvtIndex *y = it->y = c->yvt;
  const Scope *m = &c->scopes[mi];
  const char *mn = m->name, *user = m->shadow == SHADOW_PREP ? m->shadow_user : NULL;
  char plain[320];
  size_t ul = user ? strlen(user) : 0;
  it->all = !mn || !y->nm_head || (m->shadow == SHADOW_PREP && !user) || ul >= sizeof plain;
  it->next_all = 0; it->last = -1; it->ai = 0; it->nn = 0;
  if (it->all) return;
  yvt_it_name(it, mn, 1);
  if (user) {
    yvt_it_name(it, user, 1);
    if (ul > 3 && strcmp(user + ul - 3, "#pf") == 0) {
      memcpy(plain, user, ul - 3);
      plain[ul - 3] = 0;
      yvt_it_name(it, plain, 1);
      user = plain;
    }
  }
  if (is_initialize_name(user ? user : mn)) yvt_it_name(it, "new", 0);
}
static int yvt_it_next(YvtIt *it) {
  const YvtIndex *y = it->y;
  if (it->all) return it->next_all < y->n ? it->next_all++ : -1;
  for (;;) {
    int m = it->ai < y->always_n ? y->always[it->ai] : -1;
    for (int k = 0; k < it->nn; k++) {
      if (it->s[k] >= 0 && (m < 0 || it->s[k] < m)) m = it->s[k];
      if (it->tp[k] < it->te[k] && (m < 0 || y->tg_ii[it->tp[k]] < m)) m = y->tg_ii[it->tp[k]];
    }
    if (m < 0) return -1;
    if (it->ai < y->always_n && y->always[it->ai] == m) it->ai++;
    for (int k = 0; k < it->nn; k++) {
      if (it->s[k] == m) it->s[k] = y->nm_next[m];
      if (it->tp[k] < it->te[k] && y->tg_ii[it->tp[k]] == m) it->tp[k]++;
    }
    if (m > it->last) { it->last = m; return m; }
  }
}
/* Which method does block-passing call site `cid` reach? Shared by
   yield_value_type and yield_block_tails so the two agree on what counts as a
   call site of a given method. */
static int yvt_callee_index_scan(Compiler *c, int cid);
/* Each site's callee, kept as long as infer_type's memo keeps the types it
   was resolved from (infer_memo_edits), and only while that memo is in use.
   A yielding method's value asks the callee of every block call that may
   reach it -- those of its name, and every one whose name is an alias
   somewhere (yvt_may_reach) -- so on a Rails program, where the common
   names are aliases in some class, each ask resolved thousands of sites,
   and the asks of a round resolved the same site over and over: the
   resolution was 10% of a sampled window late in the fixpoint. */
static int yvt_callee_index(Compiler *c, int cid) {
  if (cid < 0 || !infer_memo_usable()) return yvt_callee_index_scan(c, cid);
  AnUtilCaches *au = an_util_caches(c);
  unsigned long edits = infer_memo_edits(c);
  if (edits != au->yci.edits || cid >= au->yci.cap) {
    if (cid >= au->yci.cap) {
      int cap = c->nt->count > cid + 1 ? c->nt->count : cid + 1;
      free(au->yci.ans); free(au->yci.recv); free(au->yci.stamp); free(au->yci.dep); free(au->yci.ndep);
      au->yci.dep = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->yci.ndep = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->yci.ans = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->yci.recv = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->yci.stamp = sp_xcalloc((size_t)cap, sizeof(unsigned));
      au->yci.cap = cap;
    }
    au->yci.edits = edits;
    au->yci.pool.n = 0;
    if (++au->yci.gen == 0) { memset(au->yci.stamp, 0, sizeof(unsigned) * (size_t)au->yci.cap); au->yci.gen = 1; }
  }
  if (au->yci.stamp[cid] == au->yci.gen) {
    if (imemo_dep_on) imemo_deps_join(au->yci.pool.v + au->yci.dep[cid], au->yci.ndep[cid]);
    return au->yci.ans[cid];
  }
  int dep[IMEMO_DEPS_MAX], rec = imemo_sub_open();
  int rmi = yvt_callee_index_scan(c, cid);
  int ndep = imemo_sub_close(rec, dep);
  /* the scan's inferences may have moved the memo on (a type found, a
     local interned): an answer from before that is not kept */
  if (infer_memo_edits(c) == au->yci.edits && cid < au->yci.cap) {
    au->yci.ans[cid] = rmi; au->yci.recv[cid] = nt_ref(c->nt, cid, "receiver"); au->yci.stamp[cid] = au->yci.gen;
    au->yci.dep[cid] = imemo_pool_keep(&au->yci.pool, dep, ndep); au->yci.ndep[cid] = ndep;
  }
  return rmi;
}
/* The class `self.class`, or a class body's `self`, names at compile time; -1 for any other receiver. */
static int yvt_self_class_ci(Compiler *c, int recv) {
  return nt_kind(c->nt, recv) == NK_SelfNode ? class_body_self_ci(c, recv) : self_class_static_ci(c, recv);
}
/* Is site `cid` known to call a method other than `mi`, which is no
   initialize? Reads the kept callee alone, so that K methods of one name
   asking each of the name's K sites do not read each site's fields. */
static int yvt_kept_other(Compiler *c, int cid, int mi, int mi_init) {
  AnUtilCaches *au = c->an_util;
  if (!au || mi_init || cid >= au->yci.cap || au->yci.stamp[cid] != au->yci.gen || !infer_memo_usable() ||
      infer_memo_edits(c) != au->yci.edits || au->yci.ans[cid] == mi) return 0;
  if (imemo_dep_on) imemo_deps_join(au->yci.pool.v + au->yci.dep[cid], au->yci.ndep[cid]);
  return 1;
}
/* The class a bare `new` in a class method builds, or one below it: the method's own. -1 for any other call, one in a
   block run on another self (instance_eval) included. */
static int yvt_bare_new_class(Compiler *c, int cid) {
  if (nt_ref(c->nt, cid, "receiver") >= 0 || ie_class_of(c, cid) >= 0 || ie_rebound_node(c, cid)) return -1;
  Scope *cs = comp_scope_of(c, cid);
  return cs && cs->is_cmethod ? cs->class_id : -1;
}
static int yvt_callee_index_scan(Compiler *c, int cid) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, cid, "name");
  int crecv = nt_ref(nt, cid, "receiver");
  int rmi = -1;
  if (crecv < 0) {
    /* in an instance_eval / exec block, on the receiver it rebinds self to,
       as the call plan resolves it */
    int iec = cn ? ie_class_of(c, cid) : -1;
    if (iec >= 0) rmi = call_target(c, cid, iec, cn, 0, NULL);
    if (rmi < 0) rmi = comp_cbody_call_mi(c, cid, cn);
    /* resolved as emission resolves it: a class method's own chain before
       a top-level def of the same name */
    if (rmi < 0 && cn) rmi = comp_self_call_mi(c, cid, cn);
    if (rmi < 0) rmi = call_target(c, cid, -1, cn, CT_TOP, NULL);
    if (rmi < 0) {
      Scope *cs = comp_scope_of(c, cid);
      if (cs->class_id >= 0) {
        rmi = call_target(c, cid, cs->class_id, cn, 0, NULL);
        /* an implicit-self call inside a class method resolves to a CLASS
           method; its block/forward feeds that method's blk_ret too */
        if (rmi < 0) rmi = call_target(c, cid, cs->class_id, cn, CT_CMETHOD, NULL);
      }
    }
    /* a bare call to a method of a module included at the top level, as
       infer_uncached resolves it: its block feeds that method's yield.
       Missed here, T.twice's return was typed from no block at all, so
       `n = twice { 2 }` under `include T` typed nil */
    if (rmi < 0 && cn) rmi = call_target(c, cid, -1, cn, CT_INCLUDED, NULL);
    /* a class method's bare `new { block }`, as `Klass.new { block }` below */
    if (rmi < 0 && is_new_name(cn)) {
      int k = yvt_bare_new_class(c, cid);
      if (k >= 0) rmi = cplan_hook_target(c, cid, k, "initialize", NULL);
    }
  }
  else {
    TyKind crt = infer_type(c, crecv);
    if (ty_is_object(crt)) rmi = call_target(c, cid, ty_object_class(crt), cn, 0, NULL);
    /* `Klass.new { block }`: the block feeds the initialize the plan
       answers the site with (cplan_hook_target), the version current
       there. A scoped receiver (`NS::Klass`) resolves by its leaf name,
       the key classes are indexed under. */
    else if (is_new_name(cn) && nt_type(nt, crecv) &&
             (nt_is_const_ref_kind(nt_kind(nt, crecv)))) {
      int nci = const_node_class_index(c, crecv);
      /* (a yielding `self.new` of the program's own takes the block first) */
      if (nci >= 0) rmi = call_target(c, cid, nci, cn, CT_CMETHOD, NULL);
      if (nci >= 0 && (rmi < 0 || !c->scopes[rmi].yields || an_new_keeps_return(c, nci, rmi))) rmi = cplan_hook_target(c, cid, nci, "initialize", NULL);
    }
    /* `Klass.m { block }` / `Mod.m { block }` / `NS::Klass.m { block }`: a
       class/module self-method (singleton). Resolve the constant and look
       up its singleton method so the block's value type flows back to m's
       return type -- instance methods resolve via the ty_is_object arm
       above (#1446). */
    else if (nt_type(nt, crecv) &&
             (nt_is_const_ref_kind(nt_kind(nt, crecv)))) {
      int nci = const_node_class_index(c, crecv);
      if (nci >= 0) rmi = call_target(c, cid, nci, cn, CT_CMETHOD, NULL);
    }
    /* a yielding method the program defines on a builtin class, which the
       plan binds to a call on a builtin value: its yield's block is this
       call's. Asked of the binding alone, not whether the plan dispatches
       directly: the dispatch moves as the receiver's type does, which no
       owner of infer_type's memo follows, and a block value kept while it
       was direct stood after it was not */
    else if (cn) {
      const CallPlan p = cplan_user_fresh(c, cid);
      if (p.mi >= 0 && p.via == UC_REOPEN && c->scopes[p.mi].yields) rmi = p.mi;
      /* `self.class.m { block }` in a class nothing is below, and a class
         body's `self.m { block }`: the one class the plan answers it with */
      else if ((p.mi < 0 || p.via != UC_REOPEN) && yvt_self_class_ci(c, crecv) >= 0)
        rmi = call_target(c, cid, yvt_self_class_ci(c, crecv), cn, CT_CMETHOD, NULL);
    }
  }
  return rmi;
}


/* A block-passing call whose receiver is poly, named like instance method
   `mi`: yvt_callee_index cannot resolve it, yet codegen dispatches it on the
   receiver's class at run time and may land on `mi` with this block. */
static int yvt_poly_recv_may_reach(Compiler *c, int cid, int mi) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, cid, "name");
  const char *mn = c->scopes[mi].name;
  if (!cn || !mn) return 0;
  /* (a method_missing is reached by a name its class lacks: asked only for
     the blk_param call's join, yvt_poly_join, where the site's block is the
     one the method's body calls) */
  int mm = !sp_streq(cn, mn) && c->an.yvt_poly_join && is_method_missing_method(mn);
  if (!mm && !sp_streq(cn, mn)) return 0;
  if (c->scopes[mi].class_id < 0 || c->scopes[mi].is_cmethod) return 0;
  /* the receiver is read once the names agree: nearly every site of the
     list is of another name, and its field scan was 7% of a Rails window */
  int crecv = nt_ref(nt, cid, "receiver");
  if (crecv < 0 || infer_type(c, crecv) != TY_POLY) return 0;
  if (!mm) return 1;
  for (int k = 0; k < c->nclasses; k++)
    if (!cls_fact_excludes(c, crecv, k) && call_target(c, cid, k, METHOD_MISSING_NAME, CT_METHODS, NULL) == mi &&
        call_target(c, cid, k, cn, 0, NULL) < 0) return 1;
  return 0;
}

/* the yield_value_type query in progress: its method, and whether that method
   is an initialize that yields. yvt_reaches reads the answer for that method
   alone, and asks itself for any other (a collector nested in the query,
   yield_block_tails through a receiver's inference, asks of its own). */
static int yvt_reaches(Compiler *c, int cid, int mi) {
  /* A `new` on a cycle of constructors hands its block to the initialize's
     proc-form clone as a proc (ctor_site_on_cycle), so it is no site of the
     initialize's own yield, which only the sites outside the cycle splice.
     A ring of N such classes otherwise answered each initialize's yield
     from all of them, the clone's copies too. */
  Scope *m = &c->scopes[mi];
  if (m->ctor_cycle && m->class_id >= 0 && !c->classes[m->class_id].is_struct &&
      is_initialize_name(comp_scope_user_name(m)) && ctor_site_on_cycle(c, cid, mi))
    return 0;
  if (yvt_callee_index(c, cid) == mi) return 1;
  /* the rest is a `new` reaching an initialize: the method's side first,
     before the site's fields are read (every site asks this of every
     yielding method) */
  int known = mi == c->an.yvt_mi_init_mi ? c->an.yvt_mi_init : -1;
  if (known == 0) return 0;
  const char *mn = c->scopes[mi].name;
  if (known < 0 && (!mn || !is_initialize_name(mn) || !c->scopes[mi].yields)) return 0;
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, cid, "name");
  int crecv = nt_ref(nt, cid, "receiver");
  if (!cn || !sp_streq(cn, "new") || nt_ref(nt, cid, "block") < 0) return 0;
  /* (a bare one in a class method that runs for a subclass runs the subclass's initialize) */
  if (crecv < 0) {
    int k = yvt_bare_new_class(c, cid);
    return k >= 0 && c->scopes[mi].class_id != k && is_descendant(c, c->scopes[mi].class_id, k) &&
           cplan_cmethod_may_run_on(c, comp_scope_of(c, cid), c->scopes[mi].class_id);
  }
  NodeKind rk = nt_kind(nt, crecv);
  if (nt_is_const_ref_kind(rk)) return 0;
  TyKind rt = infer_type(c, crecv);
  if (rt != TY_POLY && !(rt == TY_CLASS && class_var_static_ci(c, crecv) < 0)) return 0;
  int an; const int *av = nt_call_args(nt, cid, &an);
  if (!init_accepts_kw_call(c, mi, av, an)) return 0;
  int npc = 0;
  const PolyCand *pcs = comp_poly_candidates(c, "initialize", &npc);
  for (int i = 0; i < npc; i++)
    if (!c->classes[pcs[i].cls].is_struct && pcs[i].mi == mi) return 1;
  return 0;
}

typedef struct { TyKind want, found; unsigned num; } BsvArms;
static void bsv_leaf(BsvArms *a, TyKind t);
static void bsv_arms(Compiler *c, int v, BsvArms *a);

/* The value type of every `next` that leaves the block whose body is `node`
   (a nested loop, block, lambda or def binds its own). A bare `next` is nil.
   TY_UNKNOWN when there is none. The block's value is its tail joined with
   these: `{ |i| next 7 if i == 1; nil }` answers 7 or nil, and typing it from
   the tail alone made the yield nil, so `n += 1 if yield x` never counted.
   The mutable compiler is passed as infer for a live type lookup, or NULL
   to read settled types. A block store gathers individual value arms,
   since joining types may hide one of them. */
typedef struct { const Compiler *c; Compiler *infer; BsvArms *arms; TyKind r; int empty; } BlockNextCtx;
static NtWalkAction block_next_value_cb(const NodeTable *nt, int node, int depth, void *ud) {
  (void)depth;
  BlockNextCtx *u = (BlockNextCtx *)ud;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NextNode) {
    int a = nt_ref(nt, node, "arguments"); int an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (an == 1 && nt_kind(nt, av[0]) != NK_SplatNode) {
      if (!u->arms) {
        TyKind t = u->infer ? infer_type(u->infer, av[0]) : comp_ntype_settled(u->c, av[0]);
        if (t != TY_UNKNOWN) u->r = (u->r == TY_UNKNOWN) ? t : ty_unify(u->r, t);
        else u->empty |= an_empty_container_kind((Compiler *)u->c, av[0]);
      } else {
        bsv_arms(u->infer, av[0], u->arms);
      }
    } else {
      TyKind t = an == 0 ? TY_NIL : TY_POLY_ARRAY;
      if (!u->arms) u->r = (u->r == TY_UNKNOWN) ? t : ty_unify(u->r, t);
      else bsv_leaf(u->arms, t);
    }
    return NT_WALK_SKIP;
  }
  if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode || k == NK_BlockNode ||
      k == NK_LambdaNode || k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode)
    return NT_WALK_SKIP;
  return NT_WALK_CONTINUE;
}
/* An empty `[]` / `{}` handed by a `next` (`empty`, the
   an_empty_container_kind bits) has no element type of its own and types
   UNKNOWN, so the join above drops it. Beside the block's other values
   (`r`, the other `next`s', and its tail) when they are nil or of another
   kind (and, once the rounds are no longer optimistic, when nothing types
   them) it is the container it is, as for a method's `return [] if c;
   nil`: typed from the rest alone, `{ |v| next [] if v.zero? }` answered
   nil. Beside values of its own kind it is left to them. */
static TyKind block_next_empty_value(const Compiler *c, int node, Compiler *infer, int empty, TyKind r) {
  if (!empty) return r;
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *b = node >= 0 && nt_kind(nt, node) == NK_StatementsNode ? nt_arr(nt, node, "body", &n) : NULL;
  TyKind tt = !b || n <= 0 ? TY_NIL : infer ? infer_type(infer, b[n - 1]) : comp_ntype_settled(c, b[n - 1]);
  TyKind other = r == TY_UNKNOWN ? tt : tt == TY_UNKNOWN ? r : ty_unify(r, tt);
  /* (an empty Array beside an empty Hash: only a box holds both) */
  TyKind e = empty == 1 ? TY_POLY_ARRAY : empty == 2 ? TY_POLY_POLY_HASH : TY_POLY;
  if (empty == 3 || other == TY_NIL || an_empty_container_disagrees(empty, other) ||
      (other == TY_UNKNOWN && !g_infer_optimistic))
    return r == TY_UNKNOWN ? e : ty_unify(r, e);
  return r;
}
static TyKind block_next_value_type(const Compiler *c, int node, Compiler *infer, BsvArms *arms) {
  BlockNextCtx u = { c, infer, arms, TY_UNKNOWN, 0 };
  nt_walk_preorder(c->nt, node, block_next_value_cb, &u);
  if (!arms) u.r = block_next_empty_value(c, node, infer, u.empty, u.r);
  return u.r;
}

TyKind block_next_value_ty(Compiler *c, int node) {
  return block_next_value_type(c, node, c, NULL);
}

/* The value of a block whose body is `body` and whose last statement types
   `tail`: the tail joined with every `next` value. An empty `[]` or `{}`
   handed to `next` types UNKNOWN (its kind comes from its use), and the
   join dropped it: `{ |v| next [] if v.zero?; v }` typed Integer and the
   empty Array was stored into an Integer slot. It is a container all the
   same, so beside a value of another kind the block answers a boxed one;
   beside an Array (a Hash) it is built at that kind. */
TyKind block_value_join_ty(Compiler *c, int body, TyKind tail) {
  BlockNextCtx u = { c, c, NULL, TY_UNKNOWN, 0 };
  nt_walk_preorder(c->nt, body, block_next_value_cb, &u);
  TyKind r = u.r == TY_UNKNOWN ? tail : tail == TY_UNKNOWN ? u.r : ty_unify(tail, u.r);
  if (u.empty == 3) return TY_POLY;
  if (u.empty && (r == TY_NIL || r == TY_VOID || an_empty_container_disagrees(u.empty, r)))
    return TY_POLY;
  return r;
}
/* Does a fold whose accumulator `acc`, no number or object, is reassigned to
   its block's value meet a `next` value of another kind (`next 1..2 if c;
   m.push(v)`)? The accumulator then holds either, boxed. A `next` of an
   Array beside an Array (a Hash beside a Hash) is the kinds' own join. */
int fold_next_other_kind(Compiler *c, int body, TyKind acc) {
  if (body < 0 || acc == TY_UNKNOWN || acc == TY_POLY || acc == TY_NIL || ty_is_numeric(acc) || ty_is_object(acc)) return 0;
  TyKind nx = block_next_value_ty(c, body);
  if (acc == TY_STRING && (nx == TY_NIL || nx == TY_VOID)) return 0;   /* (a String slot holds nil) */
  return nx != TY_UNKNOWN && nx != acc && !(ty_is_array(nx) && ty_is_array(acc)) && !(ty_is_hash(nx) && ty_is_hash(acc));
}

TyKind block_next_value_ntype(const Compiler *c, int node) {
  return block_next_value_type(c, node, NULL, NULL);
}

/* The jump a literal block's body ends in (`break`, `redo`, `retry`,
   `return`: nt_block_tail_jump) where no `next` in the body hands the block
   a value (block_next_value_ty), so that the block never completes with one;
   -1 otherwise. `{ next 7 if f; return :r }` can still hand 7. */
int block_leaving_jump(Compiler *c, int blk) {
  int j = nt_block_tail_jump(c->nt, blk);
  return j >= 0 && block_next_value_ty(c, nt_ref(c->nt, blk, "body")) == TY_UNKNOWN ? j : -1;
}

/* Is `t` a kind block_store_value_ty answers: a concrete one that is not
   `want`? With no `want` (the receiver's elements are not known yet: a
   row read out of a table), one that no typed Array of numbers or objects
   holds. */
static int bsv_foreign(TyKind t, TyKind want) {
  TyKind k = t;
  if (k == TY_UNKNOWN || k == TY_POLY || k == TY_VOID) return 0;
  if (want != TY_UNKNOWN) return k != want;
  return !ty_is_int_or_float(k) && !ty_is_object(k);
}

/* What block_store_value_ty gathers from a block's values: the first of a
   kind bsv_foreign takes for `want`, and whether one is an Integer (1)
   and one a Float (2). A nil found first gives way to a later value of
   another kind: `x == 1 ? nil : :tag` on an Integer Array answered nil,
   the Array widened only to a nullable Integer, and the Symbol was
   stored as an Integer. The kind that holds the Symbol holds nil too. */
static void bsv_leaf(BsvArms *a, TyKind t) {
  if ((a->found == TY_UNKNOWN || (a->found == TY_NIL && t != TY_NIL)) && bsv_foreign(t, a->want))
    a->found = t;
  if (t == TY_INT) a->num |= 1;
  else if (t == TY_FLOAT) a->num |= 2;
}

/* Each value arm of expression `v` into `a`: an `if`, `unless`, `case`
   or `begin` answers each of its branches' last statements (a missing
   one nil), `&&` and `||` each side, `(e)` its last statement. The join
   of the arms can hide one the Array cannot hold: `next(x == 1 ? "s" :
   2)` is boxed, `next(x if x > 1)` a nullable Integer. */
typedef struct { Compiler *c; BsvArms *a; } BsvWalk;
static int bsv_arm_leaf(const VpLeaf *lf, void *ud) {
  BsvWalk *w = ud;
  if (lf->kind == VPK_NIL) bsv_leaf(w->a, TY_NIL);
  else if (lf->kind == VPK_EXPR || (lf->kind == VPK_GAVE_UP && lf->node >= 0))
    bsv_leaf(w->a, infer_type(w->c, lf->node));
  return 0;
}
static void bsv_arms(Compiler *c, int v, BsvArms *a) {
  if (v < 0) { bsv_leaf(a, TY_NIL); return; }
  BsvWalk w = { c, a };
  for_each_value_position(c->nt, v, VPS_ALL | VP_AND_LEFT, bsv_arm_leaf, &w);
}

/* The kind a block's value stores into an Array whose elements are `elem`
   (`a.map! { }`, `a.fill { }`), given `joined`, the block's tail type joined
   with every `next` value (block_next_value_ty), and `tail`, its last
   statement (-1 for none). The join can hide a value the Array cannot
   hold: `next nil` beside an Integer tail joins to a nullable Integer, and
   `next 1` beside `next "s"` to the boxed kind, which the store evidence
   leaves alone. So the typed Array stayed, and the nil raised TypeError or
   the String did not compile. The first value (tail or `next`, arm by arm)
   of such a kind is answered (a nil gives way to a later value of another
   kind, see bsv_leaf), and the Array widens as it does for a block
   with that one value. An `elem` not known yet (TY_UNKNOWN or TY_POLY: a
   row read out of a table) answers so only for values of mixed kinds, with
   one no Array of numbers or objects holds. `joined` otherwise. `*num`
   is set to 3 when the values hold both an Integer and a Float. */
TyKind block_store_value_ty(Compiler *c, int body, int tail, TyKind joined, TyKind elem, unsigned *num) {
  *num = 0;
  if (elem == TY_POLY) elem = TY_UNKNOWN;
  if (elem == TY_UNKNOWN ? joined != TY_POLY : joined != TY_POLY && joined != elem) return joined;
  BsvArms a = { elem, TY_UNKNOWN, 0 };
  bsv_arms(c, tail, &a);
  block_next_value_type(c, body, c, &a);
  *num = a.num;
  return a.found != TY_UNKNOWN ? a.found : joined;
}

/* The value a block forwarded out of method `emi` (`callee(&)`,
   `callee(&b)`, `callee(...)`) answers inside it. The forwarding call is one
   node in emi's body, shared by every site emi is spliced into, so the first
   concrete site's block type is not enough: when emi's sites' blocks answer
   different kinds (`machine(:x) { "s" }` and `machine(:y) { 42 }`), the value
   is only known at run time, as for a `&block.call` (#3793). Typed from the
   first site, the second site's Integer was stored into the first site's
   `const char *` and the C did not build. */
static TyKind yvt_forwarded_value(Compiler *c, int emi) {
  TyKind first = yield_value_type(c, emi);
  if (c->an.yvt_unify_all || ty_is_unknown_or_void(first)) return first;
  c->an.yvt_unify_all = 1;
  TyKind all = yield_value_type(c, emi);
  c->an.yvt_unify_all = 0;
  return all != first && all != TY_UNKNOWN ? TY_POLY : first;
}

/* Whether block-passing call `cid` hands its callee the block the enclosing
   method was given: a `...` forward, or `&b` naming that method's block
   parameter (an anonymous `&` reads it under its desugared name). Any other
   `&expr` -- a proc in a local, a lambda, a Method -- is a value of its own,
   which the callee yields to in place of the enclosing method's block. The
   yield's value, the call's, the tails read for nilability and an
   instance_exec's value all ask this one question, so they agree: the call
   was typed from the enclosing method's block while its yield ran the proc. */
int call_forwards_own_block(Compiler *c, int cid) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, cid, "block");
  if (blk < 0) return yvt_call_forwards_block(nt, cid);
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  Scope *encl = comp_scope_of(c, cid);
  int bexpr = nt_ref(nt, blk, "expression");
  const char *bpn = encl && encl->blk_param && encl->blk_param[0] ? encl->blk_param : NULL;
  const char *ben = bexpr >= 0 && nt_kind(nt, bexpr) == NK_LocalVariableReadNode
                      ? nt_str(nt, bexpr, "name") : NULL;
  return bpn && ben && sp_streq(bpn, ben);
}

/* The body of the lambda or proc literal a `&expr` block argument writes in
   place (`m(&-> { 1 })`, `m(&proc { 1 })`), or -1 for any other value. */
static int yvt_proc_arg_body(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  int bexpr = nt_ref(nt, blk, "expression");
  if (bexpr < 0) return -1;
  if (nt_kind(nt, bexpr) == NK_LambdaNode) return nt_ref(nt, bexpr, "body");
  if (nt_kind(nt, bexpr) == NK_CallNode) {
    const char *pnm = nt_str(nt, bexpr, "name");
    int pblk = nt_ref(nt, bexpr, "block");
    if (pnm && pblk >= 0 && is_proc_constructor(pnm) && nt_kind(nt, pblk) == NK_BlockNode)
      return nt_ref(nt, pblk, "body");
  }
  return -1;
}

/* What a callee yields to when the call passes a proc value of its own
   (call_forwards_own_block is 0): a literal written there types like an
   ordinary literal block, its tail being the value; any other callable is
   only known at run time, so poly. Typing it from the enclosing method's
   block made the whole call answer nil (#3688). */
static TyKind yvt_proc_arg_value(Compiler *c, int blk) {
  int pbody = yvt_proc_arg_body(c, blk);
  if (pbody < 0) return TY_POLY;
  int pn = 0; const int *pd = nt_arr(c->nt, pbody, "body", &pn);
  if (pn == 0) return TY_NIL;
  /* (a `return v` or `break v` can give a value of any kind: only known
     at run time) */
  if (vp_first_jump(c->nt, pbody, elab_return_jumps(c) | VJ_BREAK) >= 0) return TY_POLY;
  TyKind pt = infer_type(c, pd[pn - 1]);
  if (pt == TY_VOID) pt = TY_NIL;
  /* (a `next v` in the body gives v too. The proc's value arrives boxed,
     so when v and the tail are of different kinds (`next 7 if c; nil`),
     the value is only known at run time) */
  TyKind nx = block_next_value_ty(c, pbody);
  if (nx != TY_UNKNOWN && nx != pt) return TY_POLY;
  return pt == TY_UNKNOWN ? TY_POLY : pt;
}

/* The value a literal block `blk` hands the yield that runs it: its tail
   (a `{ return e }` types as e, see below), joined with what its `next`
   statements answer; nil for an empty block or a void tail. */
static TyKind yvt_literal_block_value(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  int bb = nt_ref(nt, blk, "body");
  int bn = 0; const int *bd = bb >= 0 ? nt_arr(nt, bb, "body", &bn) : NULL;
  TyKind bt;
  if (bn == 0) bt = TY_NIL;
  else if (nt_kind(nt, bd[bn - 1]) == NK_ReturnNode)
    /* `{ return e }`: a non-local return -- the yield never produces a
       value, but typing it as e's type keeps the enclosing method's
       return shape consistent (the inline emits `return e` directly). */
    bt = return_node_type(c, bd[bn - 1]);
  else bt = infer_type(c, bd[bn - 1]);
  if (bt == TY_VOID) bt = TY_NIL;
  TyKind nx = block_next_value_ty(c, bb);
  if (nx != TY_UNKNOWN) bt = (bt == TY_UNKNOWN) ? nx : ty_unify(bt, nx);
  return bt;
}
static int yvt_next_beside_untyped_tail(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int body = nt_ref(nt, blk, "body"), n = 0;
  const int *bd = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  return n > 0 && !ty_is_unknown_or_void(block_next_value_ntype(c, body)) && infer_type(c, bd[n - 1]) == TY_UNKNOWN;
}

/* yield_value_type's first-site rule, for a site that hands the method a
   real proc (a forwarded block, a Proc value): the body spliced there yields
   through the proc ABI and reads the method's one yield type, so its value
   joins whatever the first site decided. A literal block's site is spliced
   with its own block and keeps the first-site rule. */
static void yvt_first_join(TyKind *result, int *fixed, TyKind t) {
  if (!*fixed) { *result = t; *fixed = 1; return; }
  if (t != TY_UNKNOWN) *result = ty_unify(*result, t);
}
/* Is `cid` a call in method mi itself that is no site of its yield: one with
   no literal block, which hands mi's own on or passes a proc? One with a
   literal block is a site as any other (`r(n - 1) { "s" }` in r), unless
   `first`: the type every site then takes is an outside caller's. */
static int yvt_recursive_forward(Compiler *c, int cid, int mi, int first) {
  if ((int)(comp_scope_of(c, cid) - c->scopes) != mi) return 0;
  return first || nt_kind(c->nt, nt_ref(c->nt, cid, "block")) != NK_BlockNode;
}
TyKind yield_value_type(Compiler *c, int mi) {
  for (int i = 0; i < c->an.yvt_depth; i++) {
    if (c->an.yvt_mi[i] == mi) {
      infer_memo_recursion_cut();
      return TY_UNKNOWN;
    }
  }
  if (c->an.yvt_depth >= MAX_YVT_DEPTH) {
    infer_memo_recursion_cut();
    return TY_UNKNOWN;
  }
  c->an.yvt_mi[c->an.yvt_depth++] = mi;

  const NodeTable *nt = c->nt;
  TyKind result = TY_UNKNOWN;
  int pf_fwd = 0, poly_site = 0;
  YvtIndex *y = yvt_get(c);
  YvtIt yit; yvt_it_init(c, &yit, mi);
  /* The call sites that reach the method are taken in the program's order
     (prog_sort): where the first site's block answers (a method specialized
     per site keeps one), it is the site the program reaches first, whichever
     file holds it, not the one the node table happens to number first. The
     sites of the name that do not reach it, nearly all of the list on a
     large program (every `each` is a site of every each), are dropped first:
     sorting them all for each method's value was a third of a Rails
     program's fixpoint. */
  int nsite = 0, csite = 0, si = 0, *site = NULL;
  /* does the first site that answers decide (a method spliced per site), or do all of them join (yvt_unify_all)? */
  int first = (c->scopes[mi].yields || c->scopes[mi].is_lowered_yield) && !c->an.yvt_unify_all;
  int mi_init = is_initialize_name(c->scopes[mi].name ? c->scopes[mi].name : "") && c->scopes[mi].yields;
  int saved_init = c->an.yvt_mi_init, saved_init_mi = c->an.yvt_mi_init_mi;
  c->an.yvt_mi_init = mi_init; c->an.yvt_mi_init_mi = mi;
  for (int ii; (ii = yvt_it_next(&yit)) >= 0; ) {
    int cid = y->ids[ii];
    if (yvt_kept_other(c, cid, mi, mi_init) && (c->an_util->yci.recv[cid] < 0 || infer_type(c, c->an_util->yci.recv[cid]) != TY_POLY)) continue;
    if (!yvt_may_reach(c, ii, mi)) continue;
    /* skip calls inside method mi itself that hand its own block on, and,
       where the first site decides, those with a block of their own */
    if (yvt_recursive_forward(c, cid, mi, first)) continue;
    if (!yvt_reaches(c, cid, mi)) {
      if (yvt_poly_recv_may_reach(c, cid, mi)) poly_site = 1;
      continue;
    }
    SP_VEC_ENSURE(site, csite, nsite + 1, 16);
    site[nsite++] = ii;
  }
  c->an.yvt_mi_init = saved_init; c->an.yvt_mi_init_mi = saved_init_mi;
  prog_sort(c, site, nsite, y->ids);
  int fixed = 0;   /* (first: a site has decided; only the proc sites after it still join) */
  /* a site whose `next` values and tail give no one type keeps the yield typed by its first site alone */
  int as_before = 0;
  for (int k = 0; k < nsite && !as_before; k++) as_before = yvt_next_beside_untyped_tail(c, nt_ref(nt, y->ids[site[k]], "block"));
  for (int ii; (ii = si < nsite ? site[si++] : -1) >= 0; ) {
    int cid = y->ids[ii];
    /* A `callee(...)` forward carries its block implicitly inside the `...`
       (no explicit block node); treat it as a forwarded block too. */
    int fwd_args = y->fwd ? y->fwd[ii] : yvt_call_forwards_block(nt, cid);
    /* read once the site is known to reach: the sites that do not are
       nearly all of the list */
    int blk = nt_ref(nt, cid, "block");
    /* `mi(&b)` / `mi(...)`: the call forwards the block of its enclosing
       method rather than passing a literal. The value `mi` yields is then
       whatever that forwarded block produces -- the enclosing method's
       own yield value. */
    if (fwd_args || nt_call_has_block_arg(nt, cid)) {
      Scope *encl = comp_scope_of(c, cid);
      int emi = encl ? (int)(encl - c->scopes) : -1;
      /* `mi(&some_proc)`: a first-class Proc / lambda / Method value, not the
         enclosing method's own block forwarded on. */
      if (!call_forwards_own_block(c, cid)) {
        TyKind pt = yvt_proc_arg_value(c, blk);
        if (first) { yvt_first_join(&result, &fixed, pt); continue; }
        result = ty_unify(result, pt);
        continue;
      }
      TyKind ft = (emi >= 0 && emi != mi) ? yvt_forwarded_value(c, emi) : TY_UNKNOWN;
      if (ft == TY_VOID) ft = TY_NIL;
      /* (and a bound Method's wrapper, desugar_builtin_method_obj, whose
         `&__bam_b` is the block the Method's call is given: no site of its
         own types it either; and an override's that takes it as a proc may
         be the block of a call that names the method it overrides) */
      int pf_here = ft == TY_UNKNOWN && emi >= 0 &&
          (c->scopes[emi].is_proc_form || (!c->scopes[emi].yields && an_scope_overrides(c, emi)) ||
           (c->scopes[emi].def_node >= 0 && nt_str(nt, c->scopes[emi].def_node, "bam_sym")));
      if (pf_here) pf_fwd = 1;
      if (first) {
        /* (a proc form's block is any caller's: boxed) */
        if (pf_here) ft = TY_POLY;
        if (ft != TY_UNKNOWN) yvt_first_join(&result, &fixed, ft);
        continue;
      }
      result = ty_unify(result, ft);
      continue;
    }
    if (fixed && (as_before || (result != TY_NIL && result != TY_INT && result != TY_FLOAT))) continue;
    /* a block that leaves only by `break`, `redo` or `retry` (no `next`
       hands it a value: block_leaving_jump) hands the yield no value: it
       types nothing, and the next site's block does (a `return` is typed as
       its value, yvt_literal_block_value) */
    { int j = nt_kind(nt, blk) == NK_BlockNode ? block_leaving_jump(c, blk) : -1;
      if (j >= 0 && nt_kind(nt, j) != NK_ReturnNode) continue; }
    TyKind bt = yvt_literal_block_value(c, blk);
    /* A yield-inlined (or self-recursive-lowered) method is specialized per
       call site, so its internal block type is the first concrete block. A
       non-inlined method (an escaping &block called via the proc ABI) has one
       body, so its block value type must unify ALL call sites (string + int
       block -> poly). */
    /* A later block joins a first one whose slot would lose its value: nil beside a value, an Integer beside
       a Float. */
    if (first && fixed) {
      if (bt == TY_UNKNOWN) continue;
      if (result == TY_NIL && bt != TY_NIL) result = TY_POLY;
      else if (ty_is_int_or_float(result) && ty_is_int_or_float(bt) && bt != result) result = ty_unify(result, bt);
      continue;
    }
    /* (a block that only raises answers no type: the next site decides) */
    if (first) { if (bt != TY_UNKNOWN || as_before) { result = bt; fixed = 1; } continue; }
    result = ty_unify(result, bt);
  }
  /* A proc form forwarding its block (`def self.f(a, &) = g(a, &)` called
     only through a Method) hands on a real proc no literal types: its value
     is poly, where an unknown one unboxed it into the other arm's slot. */
  free(site);
  /* A saved version can also be the arm of a parent entry whose
     only block arrives through the Method's proc calling convention. */
  if (result == TY_UNKNOWN && (pf_fwd || comp_capture_def_scope(c, mi))) result = TY_POLY;
  /* The only calls were on a poly receiver (a proc parameter, a value out of a
     poly collection). They still run this method with their block, and the
     yield reads that block's value boxed, so it is poly. Left unknown, a local
     assigned from the yield (`found = yield(row)`) typed from its other writes
     alone: a nil, so the method returned nil and threw the value away. */
  if (result == TY_UNKNOWN && poly_site) result = TY_POLY;
  /* (the join of every site's block, yvt_poly_join: a boxed receiver's
     site hands a block of its own, whose value is known only at run time) */
  if (poly_site && c->an.yvt_poly_join && c->an.yvt_unify_all) result = TY_POLY;
  c->an.yvt_depth--;
  return result;
}

/* Does a call on a boxed receiver reach mi with its block: a site that runs mi as a function, where a typed
   receiver's is spliced? */
int yield_boxed_site(Compiler *c, int mi) {
  /* (a site's receiver can be the very call that asks, `instance_exec(&b).f { }` in f: cut as yield_value_type is) */
  int busy = c->an.yvt_depth >= MAX_YVT_DEPTH;
  for (int i = 0; i < c->an.yvt_depth && !busy; i++) busy = c->an.yvt_mi[i] == mi;
  if (busy) { infer_memo_recursion_cut(); return 0; }
  c->an.yvt_mi[c->an.yvt_depth++] = mi;
  int boxed = 0;
  YvtIndex *y = yvt_get(c);
  YvtIt yit; yvt_it_init(c, &yit, mi);
  for (int ii; !boxed && (ii = yvt_it_next(&yit)) >= 0; )
    boxed = yvt_may_reach(c, ii, mi) && yvt_poly_recv_may_reach(c, y->ids[ii], mi);
  c->an.yvt_depth--;
  return boxed;
}

/* The tail expression of every literal block that can reach `mi`'s yield.
   This is yield_value_type's call-site scan answering with NODES instead of a
   unified type, because nilability is a property of the producing EXPRESSION,
   not of the type it settles on -- an `Integer?` and an `Integer` both arrive
   as TY_INT, so the type alone cannot say whether the value can be nil
   (#3505). A forwarded block (`m(&b)` / `m(...)`) has no literal of its own
   and delegates to the enclosing method's tails.
   Unlike yield_value_type this collects EVERY site rather than stopping at the
   first concrete one: the caller ORs the results, and a single nilable block
   anywhere is enough to make the slot nilable. Writes at most `max` ids and
   returns how many. */
/* With yield_block_tails_next set, a literal block's `next v` (and a bare
   `next`) is one of its values too: the NextNode ids follow its tail (the
   nested blocks', lambdas', defs' and loops' own `next` excluded). Only the
   nil question asks for them (nullable_int_value). Set to 2, its `break`s
   too, for a block spliced where the break leaves with the value (instance_exec). */
int yield_block_tails_next = 0;
/* Counts the blocks yield_block_tails could not read: a proc value with no literal in sight (`m(&b)`), a lambda or
   proc a `return` or `break` can give a value, or a body with a rescue or an ensure of its own. */
int yield_block_tails_unread = 0;
static void yvt_note_unread(Compiler *c, int body, int lit) {
  int n = 0;
  if (body >= 0) nt_arr(c->nt, body, "body", &n);
  if (body < 0 ? !lit : n == 0 || (!lit && vp_first_jump(c->nt, body, elab_return_jumps(c) | VJ_BREAK) >= 0)) yield_block_tails_unread++;
}
/* Set: yield_block_tails answers the blocks that reach the method through a child's `super` too. */
int yield_block_tails_super = 0;
static int *yvt_supers_of(Compiler *c, int mi, int *n);
typedef struct { int *out; int n, max; } BlockNexts;
static int block_nexts_add(const NodeTable *nt, int jump, void *ud) {
  (void)nt;
  BlockNexts *u = ud;
  u->out[u->n++] = jump;
  return u->n >= u->max;
}

int an_block_nexts(const NodeTable *nt, int body, int *out, int max) {
  if (max <= 0) return 0;
  BlockNexts u = { out, 0, max };
  vp_each_jump(nt, body, VJ_NEXT | (yield_block_tails_next > 1 ? VJ_BREAK : 0), block_nexts_add, &u);
  return u.n;
}

/* yield_block_tails of the blocks that the supers that run mi hand it: a block or a proc of the super's own, or the
   block of the child's callers */
static int yield_super_tails(Compiler *c, int mi, int *out, int max) {
  const NodeTable *nt = c->nt;
  int n = 0, nsup, *sups = yvt_supers_of(c, mi, &nsup);
  for (int q = 0; q < nsup && n < max; q++) {
    int blk = nt_ref(nt, sups[q], "block"), lit = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
    if (!lit && (blk < 0 || call_forwards_own_block(c, sups[q]))) {
      n += yield_block_tails(c, (int)(comp_scope_of(c, sups[q]) - c->scopes), out + n, max - n);
      continue;
    }
    int body = lit ? nt_ref(nt, blk, "body") : yvt_proc_arg_body(c, blk), bn = 0;
    const int *bd = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    yvt_note_unread(c, body, lit);
    if (bn > 0) out[n++] = bd[bn - 1];
    if (yield_block_tails_next && body >= 0 && n < max) n += an_block_nexts(nt, body, out + n, max - n);
  }
  free(sups);
  return n;
}

int yield_block_tails(Compiler *c, int mi, int *out, int max) {
  if (max <= 0) return 0;
  for (int i = 0; i < c->an.yvt_depth; i++)
    if (c->an.yvt_mi[i] == mi) return 0;
  if (c->an.yvt_depth >= MAX_YVT_DEPTH) { yield_block_tails_unread++; return 0; }
  c->an.yvt_mi[c->an.yvt_depth++] = mi;

  const NodeTable *nt = c->nt;
  int n = 0;
  int init = c->scopes[mi].name && is_initialize_name(c->scopes[mi].name);
  YvtIndex *y = yvt_get(c);
  YvtIt yit; yvt_it_init(c, &yit, mi);
  for (int ii; n < max && (ii = yvt_it_next(&yit)) >= 0; ) {
    int cid = y->ids[ii];
    if (yvt_kept_other(c, cid, mi, init)) continue;
    int blk = nt_ref(nt, cid, "block");
    if (!yvt_may_reach(c, ii, mi)) continue;
    int fwd_args = y->fwd ? y->fwd[ii] : yvt_call_forwards_block(nt, cid);
    if (yvt_recursive_forward(c, cid, mi, 0)) continue;
    if (!yvt_reaches(c, cid, mi)) continue;
    if (fwd_args || nt_call_has_block_arg(nt, cid)) {
      /* a proc value of the call's own: a literal's tail, as a literal
         block's; any other arrives boxed, with no scalar nil to carry */
      if (!call_forwards_own_block(c, cid)) {
        int pbody = yvt_proc_arg_body(c, blk);
        int pn = 0; const int *pd = pbody >= 0 ? nt_arr(nt, pbody, "body", &pn) : NULL;
        yvt_note_unread(c, pbody, 0);
        if (pd && pn > 0) out[n++] = pd[pn - 1];
        if (yield_block_tails_next && pd && n < max) n += an_block_nexts(nt, pbody, out + n, max - n);
        continue;
      }
      Scope *encl = comp_scope_of(c, cid);
      int emi = encl ? (int)(encl - c->scopes) : -1;
      if (emi >= 0 && emi != mi) n += yield_block_tails(c, emi, out + n, max - n);
      continue;
    }
    int bb = nt_ref(nt, blk, "body");
    int bn = 0; const int *bd = bb >= 0 ? nt_arr(nt, bb, "body", &bn) : NULL;
    yvt_note_unread(c, bb, 1);
    if (bd && bn > 0) out[n++] = bd[bn - 1];
    if (yield_block_tails_next && bb >= 0 && n < max) n += an_block_nexts(nt, bb, out + n, max - n);
  }
  if (yield_block_tails_super && n < max) n += yield_super_tails(c, mi, out + n, max - n);
  c->an.yvt_depth--;
  return n;
}
/* The calls whose literal block reaches `mi`'s yield, as yield_block_tails
   finds them (a forwarded block delegating to the enclosing method's
   calls), into out; how many, or -1 when a chain of forwarded blocks runs
   past the walk's depth (the list is then not known to be complete). A
   method already on the walk is being listed by the frame that holds it.
   A proc handed in (`m(&pr)`) has no literal block whose parameters the
   yield binds, and is left out. */
int yield_block_calls(Compiler *c, int mi, int *out, int max) {
  if (max <= 0) return 0;
  for (int i = 0; i < c->an.yvt_depth; i++)
    if (c->an.yvt_mi[i] == mi) return 0;
  if (c->an.yvt_depth >= MAX_YVT_DEPTH) return -1;
  c->an.yvt_mi[c->an.yvt_depth++] = mi;
  const NodeTable *nt = c->nt;
  int n = 0;
  YvtIndex *y = yvt_get(c);
  YvtIt yit; yvt_it_init(c, &yit, mi);
  for (int ii; n < max && (ii = yvt_it_next(&yit)) >= 0; ) {
    int cid = y->ids[ii];
    if (!yvt_may_reach(c, ii, mi)) continue;
    int fwd_args = y->fwd ? y->fwd[ii] : yvt_call_forwards_block(nt, cid);
    if (!yvt_reaches(c, cid, mi)) continue;
    if (fwd_args || nt_call_has_block_arg(nt, cid)) {
      /* (a call in mi itself forwarding mi's own block is mi's caller's) */
      if ((int)(comp_scope_of(c, cid) - c->scopes) == mi || !call_forwards_own_block(c, cid)) continue;
      Scope *encl = comp_scope_of(c, cid);
      int emi = encl ? (int)(encl - c->scopes) : -1;
      int k = emi >= 0 && emi != mi ? yield_block_calls(c, emi, out + n, max - n) : 0;
      if (k < 0) { c->an.yvt_depth--; return -1; }
      n += k;
      continue;
    }
    /* a recursive call with a literal block reaches the yield too */
    out[n++] = cid;
  }
  c->an.yvt_depth--;
  return n;
}
/* The block value that reaches `mi` from BELOW: a child method whose `super`
   lands on mi forwards its own caller's block down. Only the middle link of a
   super chain needs this -- its own call sites are all `super`, so the site
   scan above finds none and its value would come out void. Kept separate from
   yield_value_type so that a method with real call sites keeps its per-site
   specialization instead of being pinned to a sibling's block type. */
static TyKind yvt_join(TyKind a, TyKind b) {
  return ty_is_unknown_or_void(a) ? b : ty_is_unknown_or_void(b) || a == b ? a : TY_POLY;
}
/* With `all`, the supers' methods answer every block they are entered with
   (method_block_value), not the first. */
/* The supers filed by what each may run: its plan's target and, of a version entry, the methods its arms run.
   Kept while the lookups keep their answers; 0 when they do not. A walk of every super per method grew as the
   methods times the supers. */
static void yvt_sup_file(YvtIndex *y, int t, int ii, int depth, const Compiler *c, int *cap) {
  if (t < 0 || t >= y->sup_nsc) return;
  int last = y->sup_tail[t];
  /* (filed already: a shallower visit still runs on, to what the deeper one was too deep to reach) */
  if (last >= 0 && y->sup_at[last] == ii) {
    if (y->sup_depth[last] <= depth) return;
    y->sup_depth[last] = (unsigned char)depth;
  }
  else {
    if (y->sup_nl == *cap) {
      *cap = *cap ? 2 * *cap : 64;
      y->sup_at = sp_xrealloc(y->sup_at, sizeof(int) * (size_t)*cap);
      y->sup_next = sp_xrealloc(y->sup_next, sizeof(int) * (size_t)*cap);
      y->sup_depth = sp_xrealloc(y->sup_depth, (size_t)*cap);
    }
    int l = y->sup_nl++;
    y->sup_at[l] = ii; y->sup_next[l] = -1; y->sup_depth[l] = (unsigned char)depth;
    if (last >= 0) y->sup_next[last] = l; else y->sup_head[t] = l;
    y->sup_tail[t] = l;
  }
  int to[VER_MAX_ARMS + 1], n = depth < 3 && c->scopes[t].entry != ENTRY_NONE ? ver_entry_targets((Compiler *)c, t, to, NULL) : 0;
  for (int k = 0; k < n; k++) if (to[k] != t) yvt_sup_file(y, to[k], ii, depth + 1, c, cap);
}
static int yvt_sup_index(Compiler *c, YvtIndex *y) {
  unsigned now[COMP_LOOKUP_STAMP];
  if (!comp_lookup_stamp(c, now)) return 0;
  if (y->sup_head && y->sup_memo_gen == c->ver_memo_gen && !memcmp(now, y->sup_stamp, sizeof now)) return 1;
  free(y->sup_head); free(y->sup_tail); free(y->sup_at); free(y->sup_next); free(y->sup_depth);
  y->sup_at = y->sup_next = NULL; y->sup_depth = NULL; y->sup_nl = 0; y->sup_nsc = c->nscopes;
  y->sup_memo_gen = c->ver_memo_gen;
  y->sup_head = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  y->sup_tail = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  for (int i = 0; i <= c->nscopes; i++) y->sup_head[i] = y->sup_tail[i] = -1;
  int cap = 0;
  for (int ii = 0; ii < y->sup_n; ii++) {
    Scope *cs = comp_scope_of(c, y->sup_ids[ii]);
    if (!cs || cs->class_id < 0 || !cs->name) continue;
    yvt_sup_file(y, cplan_super_target(c, y->sup_ids[ii], cs, NULL), ii, 0, c, &cap);
  }
  /* (a lookup that moved what the answers rest on keeps none) */
  unsigned after[COMP_LOOKUP_STAMP];
  memcpy(y->sup_stamp, now, sizeof now);
  if (!comp_lookup_stamp(c, after) || memcmp(now, after, sizeof now) || y->sup_memo_gen != c->ver_memo_gen) {
    y->sup_stamp[0] = now[0] + 1;
    return 0;   /* (this ask walks them all, as with nothing kept) */
  }
  return 1;
}
/* The supers that run method mi, ascending, which the caller frees: *n of them */
static int *yvt_supers_of(Compiler *c, int mi, int *n) {
  YvtIndex *y = yvt_get(c);
  /* (a method with no name, a prepend shadow, or one known by a name other
     than its def's -- an alias captured it as an earlier version and
     renamed it -- takes every super) */
  const char *mn = comp_scope_user_name(&c->scopes[mi]);
  unsigned mkey = mn ? yvt_name_key(mn) : 0;
  if (c->scopes[mi].shadow == SHADOW_PREP || (mn && !sp_streq(comp_scope_def_name(c, &c->scopes[mi]), mn))) mkey = 0;
  /* (the supers filed under mi, ascending as the walk took them; a walk of them all while nothing is kept) */
  int filed = mi < c->nscopes && yvt_sup_index(c, y), l = filed && mi < y->sup_nsc ? y->sup_head[mi] : -1;
  int nsup = 0, cap = filed ? 0 : y->sup_n;
  if (filed) for (int k = l; k >= 0; k = y->sup_next[k]) cap++;
  int *sups = sp_xmalloc(sizeof(int) * (size_t)(cap + 1));
  for (int k = l, q = 0; filed ? k >= 0 : q < y->sup_n; k = filed ? y->sup_next[k] : k, q++) {
    int ii = filed ? y->sup_at[k] : q;
    if (mkey && y->sup_key[ii] && y->sup_key[ii] != mkey) continue;
    Scope *cs = comp_scope_of(c, y->sup_ids[ii]);
    if (!cs || cs->class_id < 0 || !cs->name) continue;
    if ((int)(cs - c->scopes) == mi) continue;
    /* where the call plan binds that super: the next shadow in its own
       class (an earlier include's or extend's copy), or the superclass
       chain's method, or a version entry one of whose arms runs mi */
    if (!filed && !cplan_target_runs(c, cplan_super_target(c, y->sup_ids[ii], cs, NULL), mi)) continue;
    sups[nsup++] = y->sup_ids[ii];
  }
  *n = nsup;
  return sups;
}
static TyKind yvt_via_super(Compiler *c, int mi, int all) {
  for (int i = 0; i < c->an.yvt_depth; i++)
    if (c->an.yvt_mi[i] == mi) return TY_UNKNOWN;
  if (c->an.yvt_depth >= MAX_YVT_DEPTH) return TY_UNKNOWN;
  c->an.yvt_mi[c->an.yvt_depth++] = mi;
  const NodeTable *nt = c->nt;
  TyKind result = TY_UNKNOWN;
  int nsup, *sups = yvt_supers_of(c, mi, &nsup);   /* (a list of its own: a nested ask may file them again) */
  for (int q = 0; q < nsup; q++) {
    int cmi = (int)(comp_scope_of(c, sups[q]) - c->scopes);
    /* `super(a) { }` in the child: its own literal block is what mi's
       yield runs, not a block of the child's callers (none reaches it) */
    int sb = nt_ref(nt, sups[q], "block");
    TyKind ft;
    if (sb >= 0 && nt_kind(nt, sb) == NK_BlockNode) ft = yvt_literal_block_value(c, sb);
    /* `super(a, &pr)` with a proc value of the child's own (not the child's
       block forwarded on): mi's yield runs that proc, as a call's does */
    else if (sb >= 0 && nt_kind(nt, sb) == NK_BlockArgumentNode && !call_forwards_own_block(c, sups[q]))
      ft = yvt_proc_arg_value(c, sb);
    else {
      ft = all ? yvt_forwarded_value(c, cmi) : yield_value_type(c, cmi);
      if (all) ft = yvt_join(ft, yvt_via_super(c, cmi, 1));
      /* (a nil block beside a Float one joins to the Float, the nil riding
         beside the value: the child's blocks still differ, and the one
         super node that hands them on serves both) */
      if (all && ft != TY_POLY && ty_is_int_or_float(ft) && yield_value_diverges(c, cmi)) ft = TY_POLY;
      else if (ft == TY_UNKNOWN) ft = yvt_via_super(c, cmi, 0);
    }
    if (ft == TY_VOID) ft = TY_NIL;
    if (ft == TY_UNKNOWN) continue;
    result = all ? yvt_join(result, ft) : (result == TY_UNKNOWN) ? ft : ty_unify(result, ft);
  }
  free(sups);
  c->an.yvt_depth--;
  return result;
}
TyKind yield_value_type_via_super(Compiler *c, int mi) { return yvt_via_super(c, mi, 0); }
/* The value of the block method mi hands on, over every call and super that
   enters it: poly where two of them differ, since the one node that hands it
   on serves them all. */
TyKind method_block_value(Compiler *c, int mi) {
  TyKind t = yvt_join(yvt_forwarded_value(c, mi), yvt_via_super(c, mi, 1));
  /* `{ 2.5 }` and `{ nil }` join to a Float whose nil rides beside it, but
     the super node's slot is the plain Float: blocks that differ so box it,
     or the nil was converted to a Float and raised TypeError */
  if (ty_is_int_or_float(t) && yield_value_diverges(c, mi)) return TY_POLY;
  return t;
}
static const YieldAsk *yield_ask_top;
int yield_ask_enter(YieldAsk *a, int mi, YieldAskKind kind) {
  for (const YieldAsk *f = yield_ask_top; f; f = f->up)
    if (f->mi == mi && f->kind == kind) { infer_memo_recursion_cut(); return 0; }
  *a = (YieldAsk){ mi, kind, yield_ask_top };
  yield_ask_top = a;
  return 1;
}
void yield_ask_leave(const YieldAsk *a) { yield_ask_top = a->up; }
/* Every tail yield_block_tails finds, past the caller's buffer *out of max too: a full one may have left some out, so
   *out is then an array of its own, which the caller frees. Answers their count. */
int yield_block_tails_all(Compiler *c, int mi, int **out, int max) {
  int n = yield_block_tails(c, mi, *out, max), *v = NULL;
  while (n >= max) {
    max *= 4;
    v = sp_xrealloc(v, (size_t)max * sizeof *v);
    n = yield_block_tails(c, mi, v, max);
  }
  if (v) *out = v;
  return n;
}
/* Whether a yield-inlined method's block value type DIVERGES across its call
   sites (one caller's block returns int, another's an object): the shared
   accumulator that receives yield results must then hold a poly element (an
   sp_IntArray built from an object-returning block miscompiles, #2454). Reuses
   yield_value_type's site scan with the first-concrete break disabled. */
static int yield_value_diverges_scan(Compiler *c, int mi);
int yield_value_diverges(Compiler *c, int mi) {
  YieldAsk ask;
  if (mi < 0 || !c->scopes[mi].yields || !yield_ask_enter(&ask, mi, YA_DIVERGES)) return 0;
  int r = yield_value_diverges_scan(c, mi);
  yield_ask_leave(&ask);
  return r;
}
static int yield_value_diverges_scan(Compiler *c, int mi) {
  int sv = c->an.yvt_unify_all; c->an.yvt_unify_all = 1;
  TyKind t = yield_value_type(c, mi);
  c->an.yvt_unify_all = sv;
  if (t == TY_POLY) return 1;
  /* Asking whether the UNION is poly misses the disagreements ty_unify can
     absorb, and a nil one it always can: `nil` joined to a String is a
     nullable String, to an Integer a nullable Integer. So a method yielded to
     from two sites, one block answering a value and the other answering
     nothing, read as agreeing -- and the per-site scan then handed the FIRST
     site's type to every site, so the other's value was typed from it. With
     the nil site first, `Tempfile.create { ... find(path) }` answered nil for
     a block that plainly returns a String, and nothing was reported (#4819).
     Compare the sites themselves instead: two that answer different types
     diverge whether or not a union exists for them. */
  {
    int few[32], *tails = few, nsite = yield_block_tails_all(c, mi, &tails, 32), differ = 0;
    TyKind seen = TY_UNKNOWN; int have = 0;
    for (int i = 0; i < nsite && !differ; i++) {
      TyKind bt = tails[i] >= 0 ? infer_type(c, tails[i]) : TY_NIL;
      if (bt == TY_VOID) bt = TY_NIL;
      if (bt == TY_UNKNOWN) continue;
      if (!have) { seen = bt; have = 1; continue; }
      differ = bt != seen;
    }
    if (tails != few) free(tails);
    if (differ) return 1;
  }
  /* The blocks a super chain hands down reach the yield too: a child's
     `def m = super` entered with `{ 1 }` at one call and `{ "s" }` at
     another, or a site of mi's own beside a child's, diverge as two direct
     sites do. Read from the direct sites alone, the yield took the first
     block's type and a String block's `yield + yield` answered 0. */
  {
    TyKind s = yvt_via_super(c, mi, 1);
    if (!ty_is_unknown_or_void(s) && yvt_join(t, s) == TY_POLY) return 1;
  }
  return 0;
}
/* Does the block of some call site of mi answer a boxed value, at its tail or by a `next`? */
int yield_answer_boxed(Compiler *c, int mi) {
  int sv = c->an.yvt_unify_all; c->an.yvt_unify_all = 1;
  TyKind t = yield_value_type(c, mi);
  c->an.yvt_unify_all = sv;
  return t == TY_POLY;
}
/* Is node a yield (or its method's own `blk.call`) whose blocks answer
   different kinds? One slot that takes its value from every site, a loop's
   or a catch's, is then boxed. */
int yield_node_diverges(Compiler *c, int node) {
  node = nt_paren_single(c->nt, node);
  if (!is_yield_or_blk_param_call(c, node)) return 0;
  Scope *s = comp_scope_of(c, node);
  return s && yield_value_diverges(c, (int)(s - c->scopes));
}
/* The value type `node` contributes to an accumulator, widened to poly when it
   is a `yield` whose enclosing method's block value type diverges across call
   sites. One shared inlined body cannot size the accumulator for both an int-
   and a String-returning block: whichever site is analyzed first settles the
   slot, and the other emits into it. Used for an explicit `acc << yield(x)`
   (#2454) and for the collector an iterator builds from a `yield` block body
   -- `[x].map { |v| yield v }` inside a wrapper method (#2457). */
/* Does the program define a method of this name itself? A builtin fallback for
   a poly receiver must decline then: the user method is the likelier target. */
/* The scan below is O(nclasses * chain) per query and the fallback arms ask it
   per call site per fixpoint iteration; memoize per name. The answer depends
   only on scope/class shape, so stamp entries with the scope-index epoch (the
   same invalidation hash_new_default_arg's memo rides) plus the scope/class
   counts for the unfrozen phases where the epoch doesn't tick. */
/* Per-epoch string sets making the memo fill O(1) for the common case:
   every instance-method name any class defines, and every alias source name.
   Open-addressed; rebuilt alongside the memo on an epoch change. */
static void udm_set_clear(SpStrSet *s) { sp_strset_clear_owned(s); }
static void udm_set_add(SpStrSet *s, const char *k) { sp_strset_add_copy(s, k, 1024); }
static int udm_set_has(const SpStrSet *s, const char *k) { return sp_strset_has(s, k); }
static void udm_sets_fill(Compiler *c) {
  AnUtilCaches *au = an_util_caches(c);
  udm_set_clear(&au->udm.defined_set);
  udm_set_clear(&au->udm.aliased_set);
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].class_id >= 0 && !c->scopes[s].is_cmethod && c->scopes[s].name)
      udm_set_add(&au->udm.defined_set, c->scopes[s].name);
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++)
      udm_set_add(&au->udm.aliased_set, c->classes[k].alias_new[i]);
  au->udm.sets_stale = 0;
}
static int udm_defined_name(Compiler *c, const char *name) {
  AnUtilCaches *au = an_util_caches(c);
  if (au->udm.sets_stale) udm_sets_fill(c);
  return udm_set_has(&au->udm.defined_set, name);
}
static int udm_aliased_name(Compiler *c, const char *name) {
  AnUtilCaches *au = an_util_caches(c);
  if (au->udm.sets_stale) udm_sets_fill(c);
  return udm_set_has(&au->udm.aliased_set, name);
}
/* True if a native (C-backed) class declares `name`. Such a method is not a
   scope, so an_user_defines_method cannot see it, but it means the same thing
   to a caller: the name is not necessarily the builtin container operation. */
int an_native_defines_method(Compiler *c, const char *name) {
  if (!name) return 0;
  for (int i = 0; i < c->n_native_methods; i++)
    if (c->native_methods[i].kind == 0 && c->native_methods[i].name &&
        sp_streq(c->native_methods[i].name, name)) return 1;
  return 0;
}
/* an_user_defines_method for a call with an explicit receiver: a top-level
   def is a private method of Object, which no explicit receiver reaches, so
   it does not take the name from a builtin (`def uniq(o) = o.uniq`). */
int an_user_recv_defines_method(Compiler *c, const char *name) {
  if (!an_user_defines_method(c, name)) return 0;
  return comp_name_responder(c, -1, name, 0) < 0 || comp_name_answered(c, name, 0);
}
/* See analyze.h. */
int an_lazy_user_live(Compiler *c) {
  if (!an_user_recv_defines_method(c, "lazy")) return 0;
  if (call_target(c, -1, -1, "lazy", CT_TOP, NULL) >= 0) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (!(ci->instantiated || ci->ctor_reachable || comp_class_is_module(c, ci) || is_builtin_reopen(ci->name) ||
          k == c->toplevel_class)) continue;
    MethodLookup ml = { .def_class = -1 };
    /* (but Enumerator::Lazy's own, of builtins/enumerator_lazy.rb: of a boxed Lazy as of any other source, a chain walks it) */
    int mi = call_target(c, -1, k, "lazy", CT_METHODS, NULL);
    if (mi >= 0 && c->scopes[mi].def_node >= 0 && nt_int(c->nt, c->scopes[mi].def_node, "node_bi", 0)) continue;
    if (mi >= 0 || call_attr_target(c, -1, k, "lazy", 0, &ml)) return 1;
  }
  return 0;
}
/* See analyze.h. */
int an_lazy_user_live_at(Compiler *c, int src) {
  src = nt_paren_single(c->nt, src);
  return !(src >= 0 && nt_int(c->nt, src, "lazy_builtin", 0)) && an_lazy_user_live(c);
}
/* See analyze.h. */
int an_proc_binding_poly_user(Compiler *c) { return an_user_recv_defines_method(c, "binding"); }
/* A call of merge!, update or fetch_values with no argument is a Hash or Array
   method only when the program defines no method of that name: with one (on
   Hash, Array, Object, a module they include or prepend, ...) or an alias to
   it (`alias update keys`) the call keeps the path it took before these forms
   were accepted. */
int an_zero_arg_builtin_shadowed(Compiler *c, const char *name, int argc) {
  if (argc != 0 || !name) return 0;
  if (!sp_streq(name, "merge!") && !sp_streq(name, "update") && !sp_streq(name, "fetch_values")) return 0;
  /* asked directly, not through an_user_defines_method: the builtin-only
     derivation (a user class owning the name beside a builtin receiver) must
     keep the program's definition in view too */
  return comp_name_answered(c, name, 0) || udm_aliased_name(c, name);
}
/* `recv.members` where recv is written `<expr>.class` and its type is a
   Class value: a program with a Struct or Data class and no `members` method
   of its own (analyze_infer types it, codegen switches on the class id). */
int an_struct_members_of_class_value(Compiler *c, int recv, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (rt != TY_CLASS || !c->has_record || nt_kind(nt, recv) != NK_CallNode) return 0;
  if (!sp_streq(nt_str(nt, recv, "name"), "class") || nt_ref(nt, recv, "arguments") >= 0) return 0;
  int ncc = 0;
  comp_cmethod_candidates(c, "members", &ncc);
  if (ncc > 0 || an_user_defines_method(c, "members")) return 0;
  /* (a `class << self; attr_reader :members; end` answers the call) */
  for (int k = 0; k < c->nclasses; k++)
    if (comp_is_sg_reader(&c->classes[k], "members")) return 0;
  return 1;
}


/* May the program give a method of this name to anything, or take CRuby's away? A def, define_method and its kin,
   alias, attr_*, undef and private of the name; and a definer whose name is not a literal, which may make it. */
static int prog_touches_method_scan(Compiler *c, const char *name, int own);
/* Inference asks once per call: the result is kept until the tree or the class table grows. */
int an_prog_touches_method(Compiler *c, const char *name) {
  if (c->touch_name && sp_streq(c->touch_name, name) && c->touch_nodes == c->nt->count && c->touch_classes == c->nclasses)
    return c->touch_result;
  free(c->touch_name);
  c->touch_name = strdup(name);
  c->touch_nodes = c->nt->count;
  c->touch_classes = c->nclasses;
  return c->touch_result = prog_touches_method_scan(c, name, 0);
}
/* The same of the program's own code alone: what builtins/ defines (node_bi) is CRuby's, and a Struct or Data class
   gives only its members' readers and writers (and its name) a method. Kept for each tree and name. */
int an_prog_own_touches_method(Compiler *c, const char *name) {
  static const Compiler *memo_c; static int memo_n = -1, memo_k = -1, memo_v; static unsigned memo_ver; static char *memo_name;
  if (memo_c == c && memo_n == c->nt->count && memo_ver == c->nt->version && memo_k == c->nclasses && memo_name &&
      sp_streq(memo_name, name)) return memo_v;
  free(memo_name);
  memo_name = strdup(name);
  memo_c = c; memo_n = c->nt->count; memo_ver = c->nt->version; memo_k = c->nclasses;
  return memo_v = prog_touches_method_scan(c, name, 1);
}
/* ...otherwise than by a def (alias, define_method, attr_reader, a Struct's member, undef) */
int an_prog_own_makes_method(Compiler *c, const char *name) { return prog_touches_method_scan(c, name, 2); }
static int prog_touches_method_scan(Compiler *c, const char *name, int own) {
  const NodeTable *nt = c->nt;
  /* (`Module.class_eval "..."` and the like may define any method of Class or Module) */
  if (sp_streq(name, "set_temporary_name"))
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      const char *m = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      if (!m || recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) continue;
      if (!sp_streq(m, "class_eval") && !sp_streq(m, "module_eval") &&
          !sp_streq(m, "class_exec") && !sp_streq(m, "module_exec")) continue;
      const char *cn = nt_str(nt, recv, "name");
      if (cn && (sp_streq(cn, "Module") || sp_streq(cn, "Class"))) return 1;
    }
  /* (a Struct or Data class with no constant keeps its name where the setter does not reach) */
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].is_anon_struct && (!own || sp_streq(name, "name") || sp_streq(name, "set_temporary_name") ||
                                         sp_streq(name, "to_s") || sp_streq(name, "inspect"))) return 1;
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    const char *n = nt_str(nt, id, "name");
    if (own && (own == 2 || nt_int(nt, id, "node_bi", 0))) continue;
    if (n && sp_streq(n, name)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_UndefNode, id) {
    if (own && nt_int(nt, id, "node_bi", 0)) continue;
    int argc = 0;
    const int *argv = nt_arr(nt, id, "names", &argc);
    for (int i = 0; i < argc; i++) {
      const char *n = an_literal_name(nt, argv[i]);
      if (!n || sp_streq(n, name)) return 1;
    }
  }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (own && nt_int(nt, id, "node_bi", 0)) continue;
    if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      const char *n = nn >= 0 ? an_literal_name(nt, nn) : NULL;
      if (!n || sp_streq(n, name)) return 1;
    }
    if (k != NK_CallNode) continue;
    const char *m = nt_str(nt, id, "name");
    if (!m) continue;
    int argc = 0, first = 0;
    const int *argv = nt_call_args(nt, id, &argc);
    if (argc > 1 && (sp_streq(m, "send") || sp_streq(m, "__send__") || sp_streq(m, "public_send"))) {
      m = an_literal_name(nt, argv[0]);
      first = 1;
      if (!m) continue;
    }
    /* (a Struct's or a Data's members: `Struct.new(:to_a)`) */
    if (own && (sp_streq(m, "new") || sp_streq(m, "define")) && nt_ref(nt, id, "receiver") >= 0) {
      int r = nt_ref(nt, id, "receiver");
      const char *rn = nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
      if (rn && (sp_streq(rn, "Struct") || sp_streq(rn, "Data")))
        for (int i = 0; i < argc; i++) {
          const char *n = an_literal_name(nt, argv[i]);
          size_t l = n ? strlen(n) : 0, nl = strlen(name);
          if (nt_kind(nt, argv[i]) == NK_SplatNode || (n && (sp_streq(n, name) || (nl == l + 1 && name[l] == '=' && !strncmp(n, name, l)))))
            return 1;
        }
    }
    int one = sp_streq(m, "define_method") || sp_streq(m, "define_singleton_method") || sp_streq(m, "alias_method");
    int each = strncmp(m, "attr", 4) == 0 || sp_streq(m, "undef_method") || sp_streq(m, "remove_method");
    int hides = sp_streq(m, "private") || sp_streq(m, "protected") || sp_streq(m, "private_class_method");
    for (int i = first; i < argc && (i == first || !one); i++) {
      if (!one && !each && !hides) break;
      const char *n = an_literal_name(nt, argv[i]);
      /* (`private attr_reader :x` hands private a value: only a literal name is its own) */
      if (n ? sp_streq(n, name) : !hides) return 1;
    }
  }
  return 0;
}

int an_user_defines_method(Compiler *c, const char *name) {
  if (an_builtin_only_p()) return 0;   /* deriving the builtin-only answer (#3459) */
  /* Copied bodies are call-plan targets, not Ruby method names. */
  if (!name || comp_name_is_shadow_copy(c, name, SHADOW_PREP)) return 0;
  if (!comp_scope_index_is_frozen()) {
    /* scope shape may still change without the counts moving (renames);
       don't consult or populate the memo outside the frozen fixpoint. */
    return comp_name_answered(c, name, 0) || comp_name_responder(c, -1, name, 0) >= 0;
  }
  AnUtilCaches *au = an_util_caches(c);
  unsigned gen = comp_scope_index_gen();
  /* A frozen index only grows: the builtins' rewrites add a method per
     site, each followed by an ask. A new method can make a name defined,
     never undefined, so its name joins the set and only the "no" answers
     are asked again -- clearing everything per method made the rewrite
     pass quadratic in the methods it added. */
  if (gen == au->udm.gen && c->nclasses == au->udm.nclasses && c->nscopes > au->udm.nscopes && au->udm.nscopes >= 0) {
    for (int s = au->udm.nscopes; s < c->nscopes && !au->udm.sets_stale; s++)
      if (c->scopes[s].class_id >= 0 && !c->scopes[s].is_cmethod && c->scopes[s].name)
        udm_set_add(&au->udm.defined_set, c->scopes[s].name);
    for (int i = 0; i < au->udm.n; i++) if (au->udm.ans[i] == 0) au->udm.ans[i] = -1;
    au->udm.nscopes = c->nscopes;
  }
  if (gen != au->udm.gen || c->nscopes != au->udm.nscopes || c->nclasses != au->udm.nclasses) {
    for (int i = 0; i < au->udm.n; i++) free(au->udm.names[i]);
    au->udm.n = 0;
    if (!au->udm.cap) {
      au->udm.cap = 4096;
      au->udm.names = sp_xmalloc(sizeof(char *) * (size_t)au->udm.cap);
      au->udm.ans = sp_xmalloc((size_t)au->udm.cap);
      au->udm.next = sp_xmalloc(sizeof(int) * (size_t)au->udm.cap);
      au->udm.head = sp_xmalloc(sizeof(int) * (size_t)au->udm.cap);
      if (!au->udm.names || !au->udm.ans || !au->udm.next || !au->udm.head) { au->udm.cap = 0; }
    }
    for (int i = 0; i < au->udm.cap; i++) au->udm.head[i] = -1;
    au->udm.gen = gen; au->udm.nscopes = c->nscopes; au->udm.nclasses = c->nclasses;
    au->udm.sets_stale = 1;
  }
  unsigned b = au->udm.cap ? sp_strhash(name) & (unsigned)(au->udm.cap - 1) : 0;
  int again = -1;
  if (au->udm.cap)
    for (int i = au->udm.head[b]; i >= 0; i = au->udm.next[i])
      if (sp_streq(au->udm.names[i], name)) {
        if (au->udm.ans[i] >= 0) return au->udm.ans[i];
        again = i;
        break;
      }
  int ans = 0;
  if (udm_aliased_name(c, name)) {
    /* the name is an alias source somewhere: per-class resolution can redirect
       it, so only the full scan answers exactly (rare -- memoized above) */
    ans = comp_name_answered(c, name, 0);
  }
  else {
    /* no alias redirects this name anywhere, so resolution is the identity for
       every class: defined iff some class's own method table has it (take that
       class as the chain start) */
    ans = udm_defined_name(c, name);
  }
  if (!ans) ans = comp_name_responder(c, -1, name, 0) >= 0;
  if (again >= 0) { au->udm.ans[again] = (signed char)ans; return ans; }
  /* a full memo grows, and its buckets with it (as an_user_defines_or_reads'
     does): past 4,096 names it stopped recording, and every later name
     walked every class again at each ask */
  if (au->udm.cap && au->udm.n == au->udm.cap) {
    int ncap = au->udm.cap * 2;
    char **nn = sp_xrealloc(au->udm.names, sizeof(char *) * (size_t)ncap);
    signed char *na = sp_xrealloc(au->udm.ans, (size_t)ncap);
    int *nx = sp_xrealloc(au->udm.next, sizeof(int) * (size_t)ncap);
    int *nh = sp_xrealloc(au->udm.head, sizeof(int) * (size_t)ncap);
    if (nn) au->udm.names = nn;
    if (na) au->udm.ans = na;
    if (nx) au->udm.next = nx;
    if (nh) au->udm.head = nh;
    if (nn && na && nx && nh) {
      au->udm.cap = ncap;
      for (int i = 0; i < au->udm.cap; i++) au->udm.head[i] = -1;
      for (int i = 0; i < au->udm.n; i++) {
        unsigned h = sp_strhash(au->udm.names[i]) & (unsigned)(au->udm.cap - 1);
        au->udm.next[i] = au->udm.head[h]; au->udm.head[h] = i;
      }
      b = sp_strhash(name) & (unsigned)(au->udm.cap - 1);
    }
  }
  if (au->udm.cap && au->udm.n < au->udm.cap) {
    au->udm.names[au->udm.n] = sp_xstrdup(name);
    if (au->udm.names[au->udm.n]) {
      au->udm.ans[au->udm.n] = (signed char)ans;
      au->udm.next[au->udm.n] = au->udm.head[b]; au->udm.head[b] = au->udm.n; au->udm.n++;
    }
  }
  return ans;
}

/* an_user_defines_method, and the class side too: a singleton def
   (`def self.lambda`, one in `class << self`, a define_singleton_method or an
   alias there) answers a receiverless call whose self is that class, where
   the instance-only question above answers no. The kinds read the tree, so
   they answer before the scopes are registered; the answered question reads
   the method tables, which is where a define_singleton_method lands. */
int an_user_defines_method_any_side(Compiler *c, const char *name) {
  if (!name || an_builtin_only_p()) return 0;
  return an_user_method_kinds(c, name) || comp_name_answered_any_side(c, name);
}

TyKind yield_aware_elem_ty(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  /* the value parentheses answer: `(x; yield)` is the yield's */
  int n;
  if (vp_one(nt, node, VPS_NONE | VP_PARENS_ONLY, &n) == VP1_NODE) {
    Scope *sc = comp_scope_of(c, n);
    int mi = sc ? (int)(sc - c->scopes) : -1;
    /* (a call of the method's block parameter is the yield's explicit
       form: `o.map { |v| b.call(v) }`, which a `__send__(m, &b)` with a
       runtime name is lowered to) */
    if (mi > 0 && (nt_kind(nt, n) == NK_YieldNode || is_blk_param_call(c, n, mi)) && yield_value_diverges(c, mi))
      return TY_POLY;
  }
  return infer_type(c, node);
}

/* The statement a call with a block answers from, when the body ends in
   `if/unless block_given? ... else ... end`: the block arm's last statement. */
int block_given_tail_then_last(Compiler *c, int last) {
  const NodeTable *nt = c->nt;
  if (last < 0) return -1;
  NodeKind k = nt_kind(nt, last);
  if (!nt_is_cond_kind(k)) return -1;
  int pred = nt_ref(nt, last, "predicate");
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "receiver") >= 0) return -1;
  if (cplan_kernel_block_given_in_tree(c, pred) != KF_ALL) return -1;
  int sub = nt_ref(nt, last, k == NK_UnlessNode ? "else_clause" : "subsequent");
  if (sub < 0 || nt_kind(nt, sub) != NK_ElseNode) return -1;
  int ts = nt_ref(nt, k == NK_UnlessNode ? sub : last, "statements");
  return statements_last(nt, ts);
}

/* A forwarded yield may take the method's result type directly at the
   tail of the body or of its block arm. A yield nested in an operand
   (e.g. h[yield(x)] ||= []) needs its own value there. */
int yield_in_result_position(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  Scope *s = comp_scope_of(c, id);
  if (!s || s->body < 0) return 1;
  int body = s->body;
  if (nt_kind(nt, body) == NK_BeginNode) body = nt_ref(nt, body, "statements");
  int last = statements_last(nt, body);
  if (last < 0 || last == id) return 1;
  if (nt_kind(nt, last) == NK_IfNode && statements_last(nt, nt_ref(nt, last, "statements")) == id)
    return 1;
  return block_given_tail_then_last(c, last) == id;
}

/* How the calls of a method enter it: BP_WITH with a block or a callable
   that is never nil, BP_WITHOUT without one or with nil, both when its
   calls differ, when one hands a callable that may be nil, or when a call
   the program does not name reaches it. */
enum { BP_WITH = 1, BP_WITHOUT = 2, BP_ANY = 3 };
static int bp_method(Compiler *c, int mi, int *cut);
int an_block_param_written(Compiler *c, const Scope *s, const char *xn);
/* Is local write w a statement of its method's or its file's body, run
   whenever the body runs past it: not under a branch, a loop, a rescue or a
   block? A read after it, which the parser only makes a local read past
   the first write, then sees its value. */
static int write_is_body_stmt(Compiler *c, int w) {
  const NodeTable *nt = c->nt;
  const Scope *s = comp_scope_of(c, w);
  if (!s) return 0;
  int n = 0;
  const int *st = NULL;
  if (s->def_node >= 0) {
    int body = nt_ref(nt, s->def_node, "body");
    st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++) if (st[i] == w) return 1;
    return 0;
  }
  for (int pg = comp_kind_first(c, NK_ProgramNode); pg >= 0; pg = comp_kind_next(c, pg)) {
    int body = nt_ref(nt, pg, "statements");
    st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; st && i < n; i++) if (st[i] == w) return 1;
  }
  return 0;
}
/* Is scope si the method self whose calls are being read, or its proc form? */
static int bp_is_self(Compiler *c, int si, int self) {
  return self >= 0 && (si == self || (c->scopes[si].is_proc_form && c->scopes[si].def_node == c->scopes[self].def_node));
}
/* What callable v hands as a block: a Proc or lambda literal, a Symbol or
   a method(:x) that reaches Kernel#method (no method of the program's,
   cplan_targets) is never nil, nil is none, and anything else (a call's
   answer, an ivar, a constant) may be either. */
static int bp_value(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return BP_ANY;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_NilNode) return BP_WITHOUT;
  if (k == NK_SymbolNode || k == NK_LambdaNode || is_proc_literal(c, v)) return BP_WITH;
  return k == NK_CallNode && nt_ref(nt, v, "receiver") < 0 && nt_name_is(nt, v, SYM_METHOD) &&
         cplan_targets(c, v, NULL, 0) == 0 ? BP_WITH : BP_ANY;
}
/* What a read of local xn in scope s hands (self: the method whose calls
   are being read, whose own block adds nothing to itself). Its &block
   parameter hands how s is entered, and any other parameter, or a block's,
   either. A local hands what every write of it in s stores, each a plain
   or `||=` write that is a statement of the body (write_is_body_stmt): one
   under a branch may leave it nil, and a multiple assignment, `for`,
   `rescue =>`, `&&=` or operator write stores a value read elsewhere. */
static int bp_local(Compiler *c, Scope *s, const char *xn, int self, int *cut) {
  const NodeTable *nt = c->nt;
  LocalVar *lv = xn ? scope_local(s, xn) : NULL;
  int si = (int)(s - c->scopes);
  if (!lv || lv->is_block_param) return BP_ANY;
  /* (a block parameter the method writes holds the written value after it, not the caller's block) */
  if (lv->is_param && s->blk_param && sp_streq(s->blk_param, xn) && an_block_param_written(c, s, xn)) return BP_ANY;
  if (lv->is_param) return s->blk_param && sp_streq(s->blk_param, xn) ? (bp_is_self(c, si, self) ? 0 : bp_method(c, si, cut)) : BP_ANY;
  const NodeKind wk[] = { NK_LocalVariableWriteNode, NK_LocalVariableOrWriteNode, NK_LocalVariableTargetNode,
                          NK_LocalVariableAndWriteNode, NK_LocalVariableOperatorWriteNode };
  int bits = 0;
  for (int i = 0; i < 5; i++)
    for (int w = comp_kind_first(c, wk[i]); w >= 0; w = comp_kind_next(c, w)) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, xn) || comp_scope_of(c, w) != s) continue;
      if (i >= 2 || !write_is_body_stmt(c, w)) return BP_ANY;
      bits |= bp_value(c, nt_ref(nt, w, "value"));
    }
  return bits ? bits : BP_ANY;
}
/* What call or super id hands the method it reaches, blk its block node:
   with none, nothing, or for a `super` (implicit) or a `...` forward the
   enclosing method's own block; a literal block, a block; a forwarded
   callable, what it may hold. */
static int bp_site(Compiler *c, int id, int blk, int implicit, int self, int *cut) {
  const NodeTable *nt = c->nt;
  Scope *encl = comp_scope_of(c, id);
  int ei = encl ? (int)(encl - c->scopes) : -1;
  NodeKind bk = blk >= 0 ? nt_kind(nt, blk) : NK_NilNode;
  int ex = bk == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -2;
  if (blk < 0 && !implicit && !yvt_call_forwards_block(nt, id)) return BP_WITHOUT;
  if (bk == NK_BlockNode && !nt_pass_flag(nt, blk, NT_PF_FWD_YIELD)) return BP_WITH;
  if (ei < 0) return BP_ANY;
  if (blk < 0 || ex == -1 || bk == NK_BlockNode) return bp_is_self(c, ei, self) ? 0 : bp_method(c, ei, cut);
  if (ex >= 0 && nt_kind(nt, ex) == NK_LocalVariableReadNode) return bp_local(c, encl, nt_str(nt, ex, "name"), self, cut);
  return bp_value(c, ex);
}
/* The calls that enter method mi: those of its name, an alias of it or
   `new` the call plan says enter it (cplan_entries; one the plan cannot
   enumerate counts), the `super`s that reach it (cplan_super_target) or
   that the plan says enter it (a program `new`'s into Class#new, one it
   cannot enumerate where mi's name bounds it), and a send naming it. A send or a Method of a computed name is lowered to an
   arm per name it may take (dyn_send_arms), each a call of that name read
   above; one left unlowered, a Method of mi or an alias_method of it
   enters it either way. */
static int bp_calls(Compiler *c, int mi, int *cut) {
  const NodeTable *nt = c->nt;
  const char *mn = c->scopes[mi].name;
  if (ic_core_callback(mn, c->scopes[mi].is_cmethod)) return BP_ANY;
  imemo_dep_edits();   /* (a call of the name may be made in any scope) */
  int n = 0, bits = 0, *ids = an_scope_call_candidates(c, &c->scopes[mi], &n);
  for (int i = 0; i < n && bits != BP_ANY; i++) {
    if (nt_kind(nt, ids[i]) != NK_CallNode) continue;
    /* (a builtin `new` enters the initialize of the class it builds, and
       one on a class value the plan cannot name any: CPT_UNKNOWN) */
    int tg[CPT_MAX], nt_ = cplan_entries(c, ids[i], tg, CPT_MAX), hit = nt_ == CPT_UNKNOWN;
    for (int j = 0; j < nt_ && !hit; j++) hit = tg[j] == mi;
    if (hit) bits |= bp_site(c, ids[i], nt_ref(nt, ids[i], "block"), 0, mi, cut);
  }
  free(ids);
  for (int k = 0; k < 2 && bits != BP_ANY; k++)
    for (int id = comp_kind_first(c, k ? NK_ForwardingSuperNode : NK_SuperNode); id >= 0 && bits != BP_ANY; id = comp_kind_next(c, id)) {
      Scope *s = comp_scope_of(c, id);
      /* (a program `new`'s super into the builtin Class#new enters the
         initialize it runs: cplan_entries; one it cannot list, each method
         of the names it bounds them by) */
      int tg[CPT_MAX], nt_ = cplan_entries(c, id, tg, CPT_MAX), hit = 0;
      const char *bn[2];
      for (int j = 0, nb = nt_ == CPT_UNKNOWN ? cplan_entries_bound_names(c, id, bn) : 0; j < nb && !hit; j++)
        hit = sp_streq(bn[j], mn);
      for (int j = 0; j < nt_ && !hit; j++) hit = tg[j] == mi;
      if (hit || (s && s->class_id >= 0 && s->name && cplan_target_runs(c, cplan_super_target(c, id, s, NULL), mi)))
        bits |= bp_site(c, id, nt_ref(nt, id, "block"), 1, mi, cut);
    }
  ids = NULL;
  n = bits == BP_ANY ? 0 : an_calls_named_if(c, is_method_handoff_name, nt->count, &ids);
  for (int i = 0; i < n && bits != BP_ANY; i++) {
    int a = nt_ref(nt, ids[i], "arguments"), an = 0, arms = 0, send = is_send_family(nt_str(nt, ids[i], "name"));
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    nt_arr(nt, ids[i], "dyn_send_arms", &arms);
    if (arms > 0) continue;
    for (int j = 0; j < (send && an ? 1 : an); j++) {
      NodeKind ak = nt_kind(nt, av[j]);
      const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[j], "value") : ak == NK_StringNode ? nt_str(nt, av[j], "content") : NULL;
      /* (a Method of `new` enters initialize too: cplan_name_bound_names) */
      const char *bn[2];
      int nb = lit ? cplan_name_bound_names(lit, bn) : 0, hit = !lit;
      for (int q = 0; q < nb && !hit; q++) hit = sp_streq(bn[q], mn);
      if (!hit) continue;
      bits |= lit && send ? bp_site(c, ids[i], nt_ref(nt, ids[i], "block"), 0, mi, cut) : BP_ANY;
    }
  }
  free(ids);
  return bits ? bits : BP_ANY;
}
/* Kept per method while infer_type's memo keeps its edit count. A proc
   form is entered by the calls of the method it clones. A method on the
   stack (a forward cycle, or one yield_value_type is reading) answers
   either, and *cut keeps the answers read through it unkept. */
static int bp_method(Compiler *c, int mi, int *cut) {
  Scope *m = &c->scopes[mi];
  int memo = infer_memo_usable(), own = 0;
  unsigned long ed = infer_memo_edits(c);
  AnUtilCaches *au = an_util_caches(c);
  if (memo && m->bp_edits == ed + 1 && m->bp_gen == au->bpm.gen) {
    if (imemo_dep_on) imemo_deps_join(au->bpm.pool.v + m->bp_dep, m->bp_ndep);
    return m->bp_bits;
  }
  /* A proc form takes its block as a proc its caller (a dispatch arm, a
     Method) hands it, NULL where that call gave no block: either may come,
     whatever the calls of the method it clones give. Answered from those
     calls, a clone only ever called blockless there took its forwarded
     block for absent, and its body's block arm was emitted into the
     blockless arm's slot (an Array into an Enumerator). */
  if (!m->name || m->is_proc_form) return BP_ANY;
  for (int i = 0; i < c->an.yvt_depth; i++)
    if (c->an.yvt_mi[i] == mi) { if (cut) *cut = 1; return BP_ANY; }
  if (c->an.yvt_depth >= MAX_YVT_DEPTH) { if (cut) *cut = 1; return BP_ANY; }
  c->an.yvt_mi[c->an.yvt_depth++] = mi;
  int dep[IMEMO_DEPS_MAX], rec = memo ? imemo_sub_open() : -1;
  int bits = bp_calls(c, mi, &own);
  int ndep = memo ? imemo_sub_close(rec, dep) : -1;
  c->an.yvt_depth--;
  if (own && cut) *cut = 1;
  if (!own && memo && infer_memo_edits(c) == ed) {
    if (au->bpm.edits != ed) { au->bpm.edits = ed; au->bpm.gen++; au->bpm.pool.n = 0; }
    m->bp_edits = ed + 1; m->bp_bits = bits;
    m->bp_gen = au->bpm.gen; m->bp_ndep = ndep; m->bp_dep = imemo_pool_keep(&au->bpm.pool, dep, ndep);
  }
  return bits;
}
int method_may_lack_block(Compiler *c, int mi) { return bp_method(c, mi, NULL) != BP_WITH; }
/* Is pred true exactly when the block of method s is present (want 1:
   `blk`, `block_given?`) or exactly when it is absent (want 0: `!blk`,
   `blk.nil?`, `!block_given?`), xn the block parameter's name? */
static int bp_guard_pred(const NodeTable *nt, int pred, const char *xn, int want) {
  pred = pred >= 0 && nt_kind(nt, pred) == NK_ParenthesesNode ? nt_paren_single((NodeTable *)nt, pred) : pred;
  if (pred < 0) return 0;
  NodeKind k = nt_kind(nt, pred);
  if (want && k == NK_LocalVariableReadNode) return xn && nt_str(nt, pred, "name") && sp_streq(nt_str(nt, pred, "name"), xn);
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, pred, "name");
  int r = nt_ref(nt, pred, "receiver");
  if (!nm || nt_ref(nt, pred, "arguments") >= 0 || nt_ref(nt, pred, "block") >= 0) return 0;
  if (want) return r < 0 && sp_streq(nm, "block_given?");
  if (sp_streq(nm, "!")) return bp_guard_pred(nt, r, xn, 1);
  /* (`blk&.nil?` is nil for a nil blk, which is false: no test of absence) */
  return sp_streq(nm, "nil?") && !nt_safe_nav(nt, pred) && r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && xn &&
         nt_str(nt, r, "name") && sp_streq(nt_str(nt, r, "name"), xn);
}
/* Does statement st of a method body leave the method when its block
   (parameter xn) is nil: `return e unless blk`, `return e unless
   block_given?`, `return e if blk.nil?` / `if !blk`, with no else? */
static int bp_nil_guard_stmt(const NodeTable *nt, int st, const char *xn) {
  NodeKind k = nt_kind(nt, st);
  if ((k != NK_UnlessNode && k != NK_IfNode) || nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause") >= 0) return 0;
  if (!bp_guard_pred(nt, nt_ref(nt, st, "predicate"), xn, k == NK_UnlessNode)) return 0;
  int body = nt_ref(nt, st, "statements"), n = 0;
  const int *b = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  return n > 0 && nt_kind(nt, b[n - 1]) == NK_ReturnNode;
}
/* Is node id in the branch of an enclosing if, unless or ternary (below
   the method's body) taken only when the block (parameter xn) is present:
   `blk ? recv.map(&blk) : x`, `if block_given?`, `unless blk.nil?`, or the
   else of their negations? */
static int bp_in_present_branch(Compiler *c, int id, int body, const char *xn) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int n = id, p = par[id]; p >= 0 && n != body; n = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ElseNode && par[p] >= 0) {
      int q = par[p]; NodeKind qk = nt_kind(nt, q);
      if ((qk == NK_IfNode && nt_ref(nt, q, "subsequent") == p) || (qk == NK_UnlessNode && nt_ref(nt, q, "else_clause") == p))
        if (bp_guard_pred(nt, nt_ref(nt, q, "predicate"), xn, qk == NK_UnlessNode)) return 1;
      continue;
    }
    if ((k == NK_IfNode || k == NK_UnlessNode) && nt_ref(nt, p, "statements") == n &&
        bp_guard_pred(nt, nt_ref(nt, p, "predicate"), xn, k == NK_IfNode))
      return 1;
    if (nt_is_class_mod_def_kind(k) || k == NK_LambdaNode) return 0;
  }
  return 0;
}
/* Is the forward `&xn` of call id, in a method whose block parameter is xn
   and which writes no other value into it, after a body statement that
   returns when that block is nil (bp_nil_guard_stmt), or in a branch taken
   only when it is present (bp_in_present_branch)? The block it forwards is
   never nil, whatever the calls of the method pass. */
static int fwd_block_guarded(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  int ex = blk >= 0 ? nt_ref(nt, blk, "expression") : -1;
  if (ex < 0 || nt_kind(nt, ex) != NK_LocalVariableReadNode) return 0;
  Scope *s = comp_scope_of(c, id);
  const char *xn = nt_str(nt, ex, "name");
  if (!s || s->def_node < 0 || !s->blk_param || !xn || !sp_streq(s->blk_param, xn) || an_block_param_written(c, s, xn)) return 0;
  int body = nt_ref(nt, s->def_node, "body"), n = 0;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  if (!st) return 0;
  if (bp_in_present_branch(c, id, body, xn)) return 1;
  /* the body statement the call is in */
  const int *par = comp_parent_map(c);
  int top = id;
  while (top >= 0 && par[top] != body) top = par[top];
  if (top < 0) return 0;
  for (int i = 0; i < n && st[i] != top; i++)
    if (bp_nil_guard_stmt(nt, st[i], xn)) return 1;
  return 0;
}
static int bp_callers_callable(Compiler *c, int mi, int depth);
/* Is the block call id hands (blk its block node) none, a literal block, or
   a `&x` whose x is a Proc or nil (a Symbol, a lambda, a local of those
   types, or a block parameter of a method whose own callers pass those)? */
static int bp_block_callable(Compiler *c, int id, int blk, int depth) {
  const NodeTable *nt = c->nt;
  if (blk < 0) return !yvt_call_forwards_block(nt, id);
  NodeKind bk = nt_kind(nt, blk);
  if (bk == NK_BlockNode) return 1;
  if (bk != NK_BlockArgumentNode) return 0;
  int ex = nt_ref(nt, blk, "expression");
  if (ex < 0) return 0;
  NodeKind ek = nt_kind(nt, ex);
  if (ek == NK_SymbolNode || ek == NK_NilNode || ek == NK_LambdaNode) return 1;
  if (ek == NK_LocalVariableReadNode) {
    const Scope *xs = comp_scope_of(c, ex);
    const char *xn = nt_str(nt, ex, "name");
    if (xs && xs->blk_param && xn && sp_streq(xs->blk_param, xn) && !an_block_param_written(c, xs, xn))
      return bp_callers_callable(c, (int)(xs - c->scopes), depth + 1);
  }
  TyKind t = infer_type(c, ex);
  if (t == TY_PROC || t == TY_NIL) return 1;
  /* (asked before the local's type is known: its writes, each a plain
     write in its method's or its file's body of a Proc or lambda literal,
     a Symbol or nil, bp_value; a parameter of the name is read before) */
  const Scope *ls = ek == NK_LocalVariableReadNode ? comp_scope_of(c, ex) : NULL;
  const char *ln = nt_str(nt, ex, "name");
  if (!ls || !ln) return 0;
  for (int i = 0; i < ls->nparams; i++) if (ls->pnames[i] && sp_streq(ls->pnames[i], ln)) return 0;
  int saw = 0;
  /* (the local's writes of every kind, through the (scope, name) index) */
  for (int w = comp_lvw_first_sc(c, (int)(ls - c->scopes), ln); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, ln) || comp_scope_of(c, w) != ls) continue;
    int bv = nt_kind(nt, w) == NK_LocalVariableWriteNode && write_is_body_stmt(c, w) ? bp_value(c, nt_ref(nt, w, "value")) : BP_ANY;
    if (bv != BP_WITH && bv != BP_WITHOUT) return 0;
    saw = 1;
  }
  return saw;
}
/* Does every call that enters method mi hand it no block, a literal block
   or a Proc or nil (bp_block_callable)? 0 where a call the program does not
   name may enter it: a callback, a `super`, a Method or a send of a name
   other than a literal, a call the plan cannot enumerate. */
static int bp_callers_callable_walk(Compiler *c, int mi, int depth);
/* (a method already on the walk's stack hands on what its other callers
   hand it, which the walk below it reads) */
static int bp_cc_stack[6], bp_cc_depth;
/* Each method's answer, where it does not depend on where the walk asked
   it: a 0 whose walk met no limit (bp_cc_cut: the stack's or the depth's;
   a method on the stack answers 1, so another answer can only be 0 too),
   a 1 whose walk met no limit and no method below it on the stack
   (bp_cc_low). Kept as long as infer_type's memo keeps the types they were
   derived from (infer_memo_edits) and the tables the plan's lookups read
   stand, while that memo is in use. A method_missing's walk reads every
   `&x` of the program, each forwarded block parameter's callers in turn,
   and a send of a name other than a literal enters every method, so where
   many methods forward `&b` each walk visited the same methods over and
   over, and inference asked again for every `&x` call it typed: a program
   that required uri beside two method_missing forwarders took minutes. */
static int bp_cc_low = INT_MAX, bp_cc_cut;
/* (a 1 whose walk met a method below it on the stack holds while that
   method's frame does, bp_cc_serial, and no walk since answered 0, which
   ends what was assumed of the frames: bpcc.prov_gen) */
static unsigned bp_cc_serial[6], bp_cc_serial_n;
/* (the memo's generation for what inference holds now, 0 where it is not in use) */
static unsigned bpcc_sync(Compiler *c, int mi) {
  if (!infer_memo_usable()) return 0;
  AnUtilCaches *au = an_util_caches(c);
  unsigned long edits = infer_memo_edits(c);
  unsigned tables[3] = { comp_table_gen, comp_vis_gen, comp_instantiated_gen };
  if (edits != au->bpcc.edits || memcmp(tables, au->bpcc.tables, sizeof tables) || mi >= au->bpcc.cap) {
    if (mi >= au->bpcc.cap) {
      int cap = c->nscopes > mi + 1 ? c->nscopes : mi + 1;
      free(au->bpcc.ans); free(au->bpcc.stamp); free(au->bpcc.pstamp); free(au->bpcc.pgen); free(au->bpcc.pser); free(au->bpcc.plow);
      free(au->bpcc.dep); free(au->bpcc.depn);
      au->bpcc.dep = sp_xmalloc(sizeof(int) * (size_t)cap * IMEMO_DEPS_MAX);
      au->bpcc.depn = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->bpcc.ans = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->bpcc.stamp = sp_xcalloc((size_t)cap, sizeof(unsigned));
      au->bpcc.pstamp = sp_xcalloc((size_t)cap, sizeof(unsigned));
      au->bpcc.pgen = sp_xmalloc(sizeof(unsigned) * (size_t)cap);
      au->bpcc.pser = sp_xmalloc(sizeof(unsigned) * (size_t)cap);
      au->bpcc.plow = sp_xmalloc(sizeof(int) * (size_t)cap);
      au->bpcc.cap = cap;
    }
    au->bpcc.edits = edits;
    memcpy(au->bpcc.tables, tables, sizeof tables);
    if (++au->bpcc.gen == 0) {
      memset(au->bpcc.stamp, 0, sizeof(unsigned) * (size_t)au->bpcc.cap);
      memset(au->bpcc.pstamp, 0, sizeof(unsigned) * (size_t)au->bpcc.cap);
      au->bpcc.gen = 1;
    }
  }
  return au->bpcc.gen;
}
static int bp_callers_callable(Compiler *c, int mi, int depth) {
  for (int i = 0; i < bp_cc_depth; i++)
    if (bp_cc_stack[i] == mi) { if (i < bp_cc_low) bp_cc_low = i; return 1; }
  if (bp_cc_depth >= 6) { bp_cc_cut = 1; return 0; }
  AnUtilCaches *au = an_util_caches(c);
  unsigned gen = bpcc_sync(c, mi);
  if (gen && au->bpcc.stamp[mi] == gen) {
    imemo_deps_join(&au->bpcc.dep[(size_t)mi * IMEMO_DEPS_MAX], au->bpcc.depn[mi]);
    return au->bpcc.ans[mi];
  }
  if (gen && au->bpcc.pstamp[mi] == gen && au->bpcc.pgen[mi] == au->bpcc.prov_gen) {
    int pl = au->bpcc.plow[mi];
    if (pl < bp_cc_depth && bp_cc_serial[pl] == au->bpcc.pser[mi]) {
      if (pl < bp_cc_low) bp_cc_low = pl;
      imemo_deps_join(&au->bpcc.dep[(size_t)mi * IMEMO_DEPS_MAX], au->bpcc.depn[mi]);
      return 1;
    }
  }
  int sv_low = bp_cc_low, sv_cut = bp_cc_cut, at = bp_cc_depth;
  bp_cc_low = INT_MAX; bp_cc_cut = 0;
  bp_cc_serial[bp_cc_depth] = ++bp_cc_serial_n;
  bp_cc_stack[bp_cc_depth++] = mi;
  int dep[IMEMO_DEPS_MAX], rec = gen ? imemo_sub_open() : -1;
  int ok = bp_callers_callable_walk(c, mi, depth);
  int ndep = gen ? imemo_sub_close(rec, dep) : -1;
  bp_cc_depth--;
  int low = bp_cc_low, cut = bp_cc_cut;
  if (!ok) au->bpcc.prov_gen++;
  /* (the walk's inferences may have moved the memo on: an answer from
     before that is not kept) */
  if (gen && !cut && bpcc_sync(c, mi) == gen) {
    if (!ok || low >= at) { au->bpcc.ans[mi] = ok; au->bpcc.stamp[mi] = gen; }
    else { au->bpcc.pstamp[mi] = gen; au->bpcc.pgen[mi] = au->bpcc.prov_gen; au->bpcc.plow[mi] = low; au->bpcc.pser[mi] = bp_cc_serial[low]; }
    au->bpcc.depn[mi] = ndep;
    if (ndep > 0) memcpy(&au->bpcc.dep[(size_t)mi * IMEMO_DEPS_MAX], dep, sizeof(int) * (size_t)ndep);
  }
  bp_cc_low = low < at && low < sv_low ? low : sv_low;
  bp_cc_cut = sv_cut || cut;
  return ok;
}
static int bp_callers_callable_walk(Compiler *c, int mi, int depth) {
  const NodeTable *nt = c->nt;
  const Scope *m = &c->scopes[mi];
  if (depth > 4) { bp_cc_cut = 1; return 0; }
  if (!m->name || m->is_proc_form) return 0;
  /* a method_missing is entered by the call of a name nothing defines, so
     its block is any call's: each `&x` given anywhere is a Proc or nil */
  if (sp_streq(m->name, "method_missing") && !m->is_cmethod) {
    for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
      int b = nt_ref(nt, id, "block");
      if (b >= 0 && nt_kind(nt, b) == NK_BlockArgumentNode && !bp_block_callable(c, id, b, depth)) return 0;
    }
    return 1;
  }
  if (ic_core_callback(m->name, m->is_cmethod)) return 0;
  imemo_dep_edits();   /* (as bp_calls) */
  int n = 0, ok = 1, *ids = an_scope_call_candidates(c, (Scope *)m, &n);
  for (int i = 0; i < n && ok; i++) {
    if (nt_kind(nt, ids[i]) != NK_CallNode) continue;
    int tg[CPT_MAX], nt_ = cplan_entries(c, ids[i], tg, CPT_MAX), hit = nt_ == CPT_UNKNOWN;
    for (int j = 0; j < nt_ && !hit; j++) hit = tg[j] == mi;
    if (hit) ok = bp_block_callable(c, ids[i], nt_ref(nt, ids[i], "block"), depth);
  }
  free(ids);
  for (int k = 0; k < 2 && ok; k++)
    for (int id = comp_kind_first(c, k ? NK_ForwardingSuperNode : NK_SuperNode); id >= 0 && ok; id = comp_kind_next(c, id)) {
      const Scope *s = comp_scope_of(c, id);
      if (s && s->name && sp_streq(s->name, m->name)) ok = 0;
    }
  ids = NULL;
  n = ok ? an_calls_named_if(c, is_method_handoff_name, nt->count, &ids) : 0;
  for (int i = 0; i < n && ok; i++) {
    int a = nt_ref(nt, ids[i], "arguments"), an = 0, arms = 0, send = is_send_family(nt_str(nt, ids[i], "name"));
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    nt_arr(nt, ids[i], "dyn_send_arms", &arms);
    if (arms > 0) continue;
    for (int j = 0; j < (send && an ? 1 : an) && ok; j++) {
      NodeKind ak = nt_kind(nt, av[j]);
      const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[j], "value") : ak == NK_StringNode ? nt_str(nt, av[j], "content") : NULL;
      const char *bn[2];
      int nb = lit ? cplan_name_bound_names(lit, bn) : 0, hit = !lit;
      for (int q = 0; q < nb && !hit; q++) hit = sp_streq(bn[q], m->name);
      if (hit) ok = send && bp_block_callable(c, ids[i], nt_ref(nt, ids[i], "block"), depth);
    }
  }
  free(ids);
  return ok;
}
/* (analyze.h) */
int an_block_param_callers_callable(Compiler *c, const Scope *s) {
  return s && bp_callers_callable(c, (int)(s - c->scopes), 0);
}
/* (analyze.h) */
int an_block_param_written(Compiler *c, const Scope *s, const char *xn) {
  const NodeTable *nt = c->nt;
  if (!s || !xn) return 0;
  for (int w = comp_lvw_first_sc(c, (int)(s - c->scopes), xn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, xn) && comp_scope_of(c, w) == s) return 1;
  }
  return 0;
}
/* (analyze.h) A `&b` of the method's own block parameter is the caller's
   block only while the method writes no other value into it */
int an_fwd_block_always_nil(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int bx = nt_ref(nt, blk, "expression");
  if (bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode && an_block_param_written(c, comp_scope_of(c, bx), nt_str(nt, bx, "name")))
    return 0;
  return bp_site(c, id, blk, 0, -1, NULL) == BP_WITHOUT;
}
/* (analyze.h) */
int an_fwd_block_may_be_nil(Compiler *c, int id) {
  int blk = nt_ref(c->nt, id, "block");
  /* a `&` its maker proved non-nil (a bam wrapper's `&__bam_b` under the
     `if (__bam_b)` arm, fwd_non_nil) never answers without one */
  if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode && nt_int(c->nt, blk, "fwd_non_nil", 0))
    return 0;
  return blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode && (bp_site(c, id, blk, 0, -1, NULL) & BP_WITHOUT) &&
         !fwd_block_guarded(c, id);
}
/* See analyze.h. */
int an_fwd_block_is_named_param(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  int ex = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (ex < 0 || nt_kind(nt, ex) != NK_LocalVariableReadNode) return 0;
  const Scope *s = comp_scope_of(c, id);
  const char *xn = nt_str(nt, ex, "name");
  return s && s->blk_param && xn && sp_streq(s->blk_param, xn);
}
/* Does the program define or write a constant whose own name is `name`
   anywhere: a class or module, a plain, path or multiple-assignment write,
   or a path that ends in it (`M::Proc`, or the key `M__Proc` a nested
   class is renamed to)? Any const_set call counts too,
   since its name may be built at run time. Then a bare `Proc` may resolve
   to the program's own constant under some namespace. */
static int prog_names_const(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    const char *n = NULL;
    switch (nt_kind(nt, id)) {
    case NK_ClassNode: case NK_ModuleNode: n = class_def_name(nt, id); break;
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathNode:
    case NK_ConstantPathTargetNode:
      n = nt_str(nt, id, "name"); break;
    case NK_CallNode:
      if (is_const_set_name(nt_str(nt, id, "name"))) return 1;
      break;
    default: break;
    }
    if (!n) continue;
    /* (a class nested in a namespace is keyed by its path, `M__Proc`) */
    size_t ln = strlen(n), lm = strlen(name);
    if (sp_streq(n, name) || (ln > lm + 2 && sp_streq(n + ln - lm, name) && n[ln - lm - 1] == '_' &&
                              n[ln - lm - 2] == '_')) return 1;
  }
  return 0;
}
/* Does the program make or take away a method named `name` other than by
   def: an `alias` / `alias_method` naming it as the new name, or an
   `undef` / `undef_method` / `remove_method` naming it (a name that is not
   a literal counts, as it may)? */
static int prog_aliases_to(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
    const char *nn = an_literal_name(nt, nt_ref(nt, id, "new_name"));
    if (!nn || sp_streq(nn, name)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_UndefNode, id) {
    int n = 0;
    const int *v = nt_arr(nt, id, "names", &n);
    for (int i = 0; i < n; i++) {
      const char *nn = an_literal_name(nt, v[i]);
      if (!nn || sp_streq(nn, name)) return 1;
    }
  }
  static const char *const callers[] = { "alias_method", "undef_method", "remove_method" };
  for (int k = 0; k < 3; k++)
    for (int id = an_calls_named_first(c, callers[k]); id >= 0; id = an_calls_named_next(id)) {
      int n; const int *av = nt_call_args(nt, id, &n);
      /* (alias_method's new name is its first argument; undef_method and
         remove_method take any number) */
      int upto = k == 0 ? (n >= 1 ? 1 : 0) : n;
      if (k == 0 && n < 1) return 1;
      for (int i = 0; i < upto; i++) {
        const char *nn = an_literal_name(nt, av[i]);
        if (!nn || sp_streq(nn, name)) return 1;
      }
    }
  return 0;
}
/* Is node v among the program's top-level statements, outside any def,
   class, module or block, so that self there is main? */
static int at_main_top_level(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par) return 0;
  for (int cur = v, depth = 0; depth < 4096; depth++) {
    int p = par[cur];
    if (p < 0) return 0;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ProgramNode) return 1;
    if (pk == NK_DefNode || pk == NK_ClassNode || pk == NK_ModuleNode || pk == NK_SingletonClassNode ||
        pk == NK_BlockNode || pk == NK_LambdaNode) return 0;
    cur = p;
  }
  return 0;
}
/* Does `method(:sym)` at call v certainly find sym on main, so the capture
   cannot raise? Codegen captures the callable before it evaluates the
   walk's receiver, where CRuby evaluates the receiver first: a capture
   that raises NameError would skip the receiver's side effects. sym is a
   Kernel function or a method every object answers (also when the
   desugar retargeted the call at the builtin's `__bam_N` wrapper), or a
   plain `def` of it written directly among the top-level statements,
   earlier in the same file than v. An alias, undef or remove_method of
   the name anywhere denies: the program may take it away first. */
static int method_target_on_main(Compiler *c, int v, const char *sym) {
  const NodeTable *nt = c->nt;
  if (!sym || prog_aliases_to(c, sym)) return 0;
  if (is_kernel_module_function(sym) || builtin_object_method_known(sym)) return 1;
  const int *par = comp_parent_map(c);
  if (!par) return 0;
  int vf = nt_int(nt, v, "node_file", 0), vl = nt_int(nt, v, "node_line", 0), vc = nt_int(nt, v, "node_col", 0);
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (!dn || !sp_streq(dn, sym)) continue;
    /* (a builtin's Method wrapper the desugar retargeted the call at,
       `__bam_N`: the builtin it stands for, by the name stamped on it) */
    const char *orig = nt_str(nt, d, "bam_sym");
    if (orig) {
      if (!prog_aliases_to(c, orig) && (is_kernel_module_function(orig) || builtin_object_method_known(orig))) return 1;
      continue;
    }
    if (nt_ref(nt, d, "receiver") >= 0) continue;
    int st = par[d], pg = st >= 0 ? par[st] : -1;
    if (st < 0 || nt_kind(nt, st) != NK_StatementsNode || pg < 0 || nt_kind(nt, pg) != NK_ProgramNode) continue;
    int df = nt_int(nt, d, "node_file", 0), dl = nt_int(nt, d, "node_line", 0), dc = nt_int(nt, d, "node_col", 0);
    if (df == vf && (dl < vl || (dl == vl && dc < vc))) return 1;
  }
  return 0;
}
/* Is node v a callable written in place? A lambda literal anywhere: it is
   syntax, which no program redefines, and self plays no part. A call
   naming one (`proc { }`, `lambda { }` or `Proc.new { }` with a literal
   block, or a receiverless `method(:name)` whose name main certainly
   answers, method_target_on_main) only among the top-level statements, where self is main and has Kernel: elsewhere self may lack
   the method (a class method naming an instance method, a BasicObject
   self), where CRuby raises and these calls still build a callable. Even
   there, a program that defines a method of the name on either side, or
   makes or removes one by alias or undef, denies, and so does one that
   defines or writes a constant named Proc, for `Proc.new`. Read from the
   tree, not from a type an early pass may still widen, so the type rule
   and codegen ask the same question. */
static int fwd_callable_literal(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_LambdaNode) return 1;
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, v, "name");
  int recv = nt_ref(nt, v, "receiver"), blk = nt_ref(nt, v, "block"), argc = 0;
  nt_call_args(nt, v, &argc);
  if (!nm || !at_main_top_level(c, v) || an_user_defines_method(c, nm) || comp_name_answered_any_side(c, nm) ||
      prog_aliases_to(c, nm)) return 0;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  if (sp_streq(nm, "method")) {
    if (recv >= 0 || argc != 1 || blk >= 0) return 0;
    int a0 = nt_call_args(nt, v, &argc)[0];
    return nt_kind(nt, a0) == NK_SymbolNode && method_target_on_main(c, v, nt_str(nt, a0, "value"));
  }
  int literal_blk = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && argc == 0;
  if (sp_streq(nm, "proc") || sp_streq(nm, "lambda")) return recv < 0 && literal_blk;
  if (sp_streq(nm, "new")) {
    const char *cn = rk == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
    return cn && sp_streq(cn, "Proc") && literal_blk && !prog_names_const(c, "Proc");
  }
  return 0;
}
/* See analyze.h. */
int an_fwd_block_callable_value(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  int ex = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (ex < 0) return 0;
  if (fwd_callable_literal(c, ex)) return 1;
  if (nt_kind(nt, ex) != NK_LocalVariableReadNode) return 0;
  /* a local: every write of it anywhere in the program is a plain one of
     a callable written in place (a write of the name in another method
     denies too, which only errs to the raise master has) */
  const char *xn = nt_str(nt, ex, "name");
  const NodeKind wk[] = { NK_LocalVariableWriteNode, NK_LocalVariableOrWriteNode, NK_LocalVariableTargetNode,
                          NK_LocalVariableAndWriteNode, NK_LocalVariableOperatorWriteNode };
  int any = 0;
  for (int i = 0; i < 5; i++)
    for (int w = comp_kind_first(c, wk[i]); w >= 0; w = comp_kind_next(c, w)) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !xn || !sp_streq(wn, xn)) continue;
      if (i != 0 || !fwd_callable_literal(c, nt_ref(nt, w, "value"))) return 0;
      any = 1;
    }
  return any;
}

TyKind dispatch_ret_over(Compiler *c, int cid, const char *name, int cmeth, int base_mi, TyKind r,
                         int call_id) {
  int nd = 0, opw = call_id >= 0 && nt_int(c->nt, call_id, "op_write", 0);
  /* (a pin answers the call's own name: the == that a pinned != or === runs is looked up in each class) */
  const char *pinned = call_id >= 0 && cplan_pinned(c, call_id) ? nt_str(c->nt, call_id, "name") : NULL;
  const int *ds = pinned && sp_streq(pinned, name) ? NULL : comp_descendants(c, cid, &nd);
  for (int i = 0; i < nd; i++) {
    /* (a descendant no reached code names has no instance, and the dispatch
       has no arm for it, as dispatch_impl_count counts: its override does not
       widen the answer, or a call the plan binds to the one method left
       answered that method's object as a boxed value) */
    if (c->classes[ds[i]].unreferenced) continue;
    int kmi = call_target(c, call_id, ds[i], name, cmeth ? CT_CMETHOD : 0, NULL);
    if (kmi < 0 || kmi == base_mi) continue;
    TyKind kr = call_id >= 0 && c->scopes[kmi].yields ? method_call_ret(c, kmi, call_id) : (TyKind)c->scopes[kmi].ret;
    /* (`x op= v` leaves x the class it has where an override answers an object of a class below it) */
    if (opw && ty_is_object(r) && ty_is_object(kr) && is_descendant(c, ty_object_class(kr), ty_object_class(r))) continue;
    r = ty_unify(r, kr);
  }
  return r;
}

/* A tail yield specializes to its block, but an earlier return still leaves
   the same call. Keep both values in the inline result's type. A block that
   hands back no value (it raises, or ends in a puts) leaves the call through
   that return or with nil, so the void joins as nil: taken as the whole
   answer, `return c.to_s if ok?; yield` given `{ raise ... }` dropped the
   String the return gave and the call read nil. */
static TyKind method_yield_ret(Compiler *c, int mi, TyKind ret) {
  TyKind own = (TyKind)c->scopes[mi].ret;
  if (!ty_is_unknown_or_void(own) && ret != TY_UNKNOWN &&
      scope_has_return(c, mi)) return ty_unify(own, ret == TY_VOID ? TY_NIL : ret);
  return ret;
}

/* The values of a method pinned to its guard's Enumerator (Scope.ret_pin_guard)
   other than the guard's, joined: what a call with a block answers. 0 when
   the walk of its values gives up or there are none (the pin stands);
   otherwise 1, with *out the join, TY_UNKNOWN while a value is not typed yet. */
static int pinned_block_form_ret(Compiler *c, int mi, TyKind *out) {
  /* (the methods whose values are being joined: one of them that calls
     itself with its block, `Paged.new(n).each(&block)` as each's last
     value, asks its own answer from inside it. That value is not typed
     yet, as any leaf still unknown; asked again without end, the
     inference overran the stack) */
  static int active[32], nactive;
  for (int i = 0; i < nactive; i++) if (active[i] == mi) { *out = TY_UNKNOWN; return 1; }
  if (nactive == 32) { *out = TY_UNKNOWN; return 1; }
  int lv[16], has_nil = 0;
  int n = comp_method_leaves(c, mi, lv, 16, VL_NIL, &has_nil);
  TyKind acc = TY_UNKNOWN;
  int any = 0, nil = 0;
  active[nactive++] = mi;
  for (int i = 0; i < n; i++) {
    if (lv[i] == c->scopes[mi].ret_pin_guard || return_in_lambda(c, lv[i])) continue;   /* a lambda's return leaves the lambda */
    TyKind t = infer_type(c, lv[i]);
    any = 1;
    if (t == TY_UNKNOWN) { nactive--; *out = TY_UNKNOWN; return 1; }
    if (t == TY_VOID) t = TY_NIL;
    nil |= t == TY_NIL;
    acc = ty_unify(acc, t);
  }
  /* a path that answers nil (a bare `return`, an arm left out) adds no value to the walk, but it is one */
  if (any && n >= 0 && has_nil) { nil = 1; acc = ty_unify(acc, TY_NIL); }
  /* an Integer or a Float beside a nil is boxed: the nil flag of a call's slot is a mark that settles later */
  if (nil && (ty_is_int_or_float(acc))) acc = TY_POLY;
  nactive--;
  *out = acc;
  return any;
}

/* The value of a pinned method once it is emitted as one function (a lowered
   yielder, a &block held in a cell): both arms are live at run time, so the
   Enumerator the pin stands for joins the values of the body proper, as
   ret_noblock joins ret. Joined with ret_noblock alone, the pin was the whole
   answer, and the `self` an each-like method falls off its end with was a
   program object returned from a function typed sp_Enumerator * (an
   ActionController::Parameters#each_value with a block). */
TyKind pinned_guard_unpin_ret(Compiler *c, int mi) {
  TyKind r = (TyKind)c->scopes[mi].ret;
  if (c->scopes[mi].ret_noblock != TY_UNKNOWN) r = ty_unify(r, (TyKind)c->scopes[mi].ret_noblock);
  TyKind t;
  if (c->scopes[mi].ret_pin_guard >= 0 && pinned_block_form_ret(c, mi, &t) &&
      !ty_is_unknown_or_void(t))
    r = ty_unify(r, t);
  return r;
}

/* Is `node`, the tail of method mi, a `super` that hands mi's block on
   (`super()`, a bare `super`, `super(&b)` naming mi's own &b) to a parent
   whose tail is a yield, a call of its &block, or such a super again? The
   parent is spliced into mi's caller as a yield-tailed body is
   (emit_super_inline), so a call of mi with a block answers that site's
   block value, not a value mi's other call sites gave the chain. */
static int super_hands_block_tail(Compiler *c, int node, int mi, int depth) {
  const NodeTable *nt = c->nt;
  if (node < 0 || mi < 0 || mi >= c->nscopes || depth > 8) return 0;
  NodeKind k = nt_kind(nt, node);
  if (!nt_is_super_kind(k)) return 0;
  int blk = nt_ref(nt, node, "block");
  if (blk >= 0) {
    const char *bp = c->scopes[mi].blk_param;
    int be = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
    if (!bp || !*bp || be < 0 || nt_kind(nt, be) != NK_LocalVariableReadNode ||
        !sp_streq(nt_str(nt, be, "name"), bp))
      return 0;
  }
  int pmi = cplan_super_target(c, node, &c->scopes[mi], NULL);
  if (pmi < 0 || pmi >= c->nscopes || pmi == mi) return 0;
  int plast = scope_body_last(c, pmi);
  if (plast < 0) return 0;
  if (nt_kind(nt, plast) == NK_YieldNode || is_blk_param_call(c, plast, pmi)) return 1;
  return super_hands_block_tail(c, plast, pmi, depth + 1);
}
/* Does method mi fall off its end through such a super? */
int method_hands_block_tail(Compiler *c, int mi) {
  if (mi < 0 || mi >= c->nscopes) return 0;
  return super_hands_block_tail(c, scope_body_last(c, mi), mi, 0);
}
TyKind method_call_ret(Compiler *c, int mi, int call_id) {
  IMEMO_DEP_SCOPE(mi);   /* (the method's value is read here) */
  int last = scope_body_last(c, mi);
  /* `if block_given? ... yield ... else ... end`: the call with a block
     answers from the block arm, typed per call site like a yield tail */
  int tl = block_given_tail_then_last(c, last);
  if (tl >= 0) last = tl;
  int is_yield = last >= 0 && nt_kind(c->nt, last) == NK_YieldNode;
  /* A force-lowered Enumerable #each returns self (its ret is pinned to the
     defining class), not the block's value -- the per-call-site block typing
     below is only for the value-carrying (self-recursive) lowering. */
  if (c->scopes[mi].is_lowered_yield && ty_is_object(c->scopes[mi].ret))
    return c->scopes[mi].ret;
  /* Lowered because a yield sits in a lifted Thread/Fiber body: the method's
     value is its own tail (`t.value`), not the block's (#3355). */
  if (c->scopes[mi].lowered_lifted_yield) return c->scopes[mi].ret;
  /* Every remaining lowered method answers its own declared return, for one of
     two reasons that used to be separate arms:
       - its value is its OWN tail rather than the block's (`walk` ends in
         `nil`, not in a yield). Reading the block's type here made the caller
         discard a real answer as nil (#4145);
       - its value IS the block's, and one function serves every call site, so
         the signature is poly and the call site must read what the function
         returns rather than the per-site block type -- which held only while
         the raw carrier happened to fit, i.e. for scalars.
     The two conditions are exhaustive over is_lowered_yield, which is why the
     per-call-site arm below no longer names it. */
  if (c->scopes[mi].is_lowered_yield) return c->scopes[mi].ret;
  /* A tail that calls the &block param of a method that also uses the
     block as a value (`@last = block; block.call`): nothing splices the
     block, the call site passes a proc and reads what the one function
     returns, which sites with blocks of different types box */
  if (!is_yield && c->scopes[mi].blk_param_value_use && is_blk_param_call(c, last, mi))
    return c->scopes[mi].ret;
  /* A tail that calls the &block param (or hands it to instance_exec or a
     super) of a method no call splices -- it calls itself, or returns
     explicitly, so it is the one function with &blk a proc parameter
     (yields stays 0) -- answers what that function returns, which sites
     with blocks of different types box. */
  if (!is_yield && !c->scopes[mi].yields && c->scopes[mi].blk_param && c->scopes[mi].blk_param[0] &&
      (is_blk_param_call(c, last, mi) || ie_forwards_block_tail(c, last) || super_hands_block_tail(c, last, mi, 0)))
    return c->scopes[mi].ret;
  /* A yield-tailed inlined method, or a tail that calls the &block param:
     the block is spliced per call site, so use that site's block body type. */
  if (is_yield || is_blk_param_call(c, last, mi) || ie_forwards_block_tail(c, last) ||
      super_hands_block_tail(c, last, mi, 0)) {
    int blk = nt_ref(c->nt, call_id, "block");
    /* `callee(&b)` / `callee(...)` forwards the block active in the enclosing
       method (a `...` forward carries it implicitly, with no block node), so
       the value `callee` yields is whatever that forwarded block produces --
       i.e. the enclosing method's own per-call-site yield value. */
    int fwd = nt_call_has_block_arg(c->nt, call_id);
    if (!fwd && blk < 0) fwd = yvt_call_forwards_block(c->nt, call_id);
    /* `callee(&lp)` with a proc of the call's own: the yield runs that
       proc, so the call answers its value, as the yield is typed. Read
       through the enclosing method's block, `lp = proc { "lp" }; m(&lp)`
       inside a method given `{ :blk }` answered a Symbol, and the String
       the proc returned was unboxed into it as an empty one. */
    if (fwd && !call_forwards_own_block(c, call_id)) return yvt_proc_arg_value(c, blk);
    if (fwd) {
      Scope *encl = comp_scope_of(c, call_id);
      int emi = encl ? (int)(encl - c->scopes) : -1;
      if (emi >= 0 && emi != mi) {
        TyKind ft = yvt_forwarded_value(c, emi);
        TyKind nb = tl >= 0 && bp_method(c, emi, NULL) != BP_WITH ? c->scopes[mi].ret_noblock : TY_UNKNOWN;
        if (!ty_is_unknown_or_void(ft))
          return method_yield_ret(c, mi, nb == TY_UNKNOWN ? ft : ty_unify(ft, nb));
      }
    }
    if (blk >= 0) {
      int bbody = nt_ref(c->nt, blk, "body");
      int bn = 0; const int *bb = bbody >= 0 ? nt_arr(c->nt, bbody, "body", &bn) : NULL;
      if (bn > 0) {
        NodeKind lk = nt_kind(c->nt, bb[bn - 1]);
        if (lk == NK_ReturnNode)
          return method_yield_ret(c, mi, return_node_type(c, bb[bn - 1]));  /* `{ return e }`: see yield_value_type */
        /* A `next v` leaves the block with v, so the call answers v's type
           joined with the tail's, as yield_value_type joins them. Typed from
           the tail alone, `run { next true if c; nil }` was a nil call: `p`
           folded it to "nil", and with a String tail the boxed union was
           stored into a `const char *` and the C did not compile. */
        TyKind bt = infer_type(c, bb[bn - 1]);
        TyKind nx = block_next_value_ty(c, bbody);
        if (nx != TY_UNKNOWN) {
          if (bt == TY_VOID) bt = TY_NIL;
          bt = bt == TY_UNKNOWN ? nx : ty_unify(bt, nx);
        }
        return method_yield_ret(c, mi, bt);
      }
    }
  }
  /* a pinned `return enum_for(:m) unless block_given?` method called with
     a block of its own answers what the rest of its body does */
  if (c->scopes[mi].ret_pin_guard >= 0) {
    int blk = nt_ref(c->nt, call_id, "block");
    if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode && !nt_pass_flag(c->nt, blk, NT_PF_FWD_YIELD)) {
      TyKind t;
      if (pinned_block_form_ret(c, mi, &t)) return t;
    }
    /* `m(&f)` with a proc value: whether there is a block is decided at run
       time (the proc may be nil), so the guard's Enumerator and the values
       of the body proper are both live, and the call answers their union.
       Read as the pin alone, a `self` tail landed in the Enumerator slot as
       nil. The union waits while a value is not typed yet. */
    if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode) {
      TyKind t;
      if (pinned_block_form_ret(c, mi, &t)) {
        if (t == TY_UNKNOWN) return TY_UNKNOWN;
        return ty_unify((TyKind)c->scopes[mi].ret, t == TY_VOID ? TY_NIL : t);
      }
    }
  }
  /* `return x unless block_given?`: a blockless call site reads the value
     of that return, one with a block the value of the body proper */
  if (c->scopes[mi].yields && c->scopes[mi].ret_noblock != TY_UNKNOWN) {
    int blk = nt_ref(c->nt, call_id, "block");
    int fwd = blk < 0 && yvt_call_forwards_block(c->nt, call_id);
    if (blk < 0 && !fwd) return c->scopes[mi].ret_noblock;
    /* `m(&f)` with a proc value: whether there is a block is decided at run
       time (the proc may be nil), so both arms are live and the call
       answers their union. Typed from the block arm alone, the else arm's
       Enumerator landed in the block arm's array slot and the C did not
       build (a boxed receiver's `filter_map(&f)`). */
    if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode)
      return ty_unify(c->scopes[mi].ret, c->scopes[mi].ret_noblock);
  }
  /* the `{ |__fwd| yield __fwd }` a forwarded `&b` became: the enclosing
     method's own calls decide which arm runs, and when they differ the call
     answers the union (`def g(&b) = a.take_while(&b)` called both ways
     answers an Array or an Enumerator). A node's type only ever derives
     from unknown, so until the else arm is typed the answer waits rather
     than settling on the block arm's. */
  if (c->scopes[mi].yields) {
    int blk = nt_ref(c->nt, call_id, "block");
    if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode && nt_pass_flag(c->nt, blk, NT_PF_FWD_YIELD)) {
      Scope *encl = comp_scope_of(c, call_id);
      int up = encl ? bp_method(c, (int)(encl - c->scopes), NULL) : BP_ANY;
      if (up != BP_WITH) {
        if (c->scopes[mi].ret_noblock == TY_UNKNOWN) return TY_UNKNOWN;
        if (up == BP_WITHOUT) return c->scopes[mi].ret_noblock;
        return ty_unify(c->scopes[mi].ret, c->scopes[mi].ret_noblock);
      }
    }
  }
  return c->scopes[mi].ret;
}
/* Is every call of the method around call_id given a block (bp_method's BP_WITH)? method_call_ret types the
   `{ |__fwd| yield __fwd }` a forwarded `&b` became by the block arm alone there, and codegen decides the
   spliced `block_given?` by it too (static_block_given_cond). */
int an_encl_always_given_block(Compiler *c, int call_id) {
  Scope *encl = call_id >= 0 ? comp_scope_of(c, call_id) : NULL;
  return encl && bp_method(c, (int)(encl - c->scopes), NULL) == BP_WITH;
}
/* Which classes' own yielding `self.new` keeps the single return its calls are typed by: one with a `new` call
   handing it a block of the method around it that reaches that method only on some of its calls (`new(&b)` called
   both ways), and one whose super hands a block argument on to `initialize`. Read in one walk over the calls and
   the supers, and again when the nodes change. */
static void an_new_keeps_walk(Compiler *c, char *keep) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (r < 0 || !nt_is_const_ref_kind(nt_kind(nt, r)) || !is_new_name(nt_str(nt, id, "name"))) continue;
    int fwd = blk < 0 ? yvt_call_forwards_block(nt, id) : nt_kind(nt, blk) != NK_BlockNode && call_forwards_own_block(c, id);
    if (!fwd) continue;
    int ci = const_node_class_index(c, r);
    Scope *encl = comp_scope_of(c, id);
    if (ci >= 0 && encl && bp_method(c, (int)(encl - c->scopes), NULL) == BP_ANY) keep[ci] = 1;
  }
  NT_FOREACH_KIND(nt, NK_SuperNode, id) {
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) continue;
    Scope *s = comp_scope_of(c, id);
    if (!s || !s->is_cmethod || s->class_id < 0 || !s->name || !is_new_name(s->name)) continue;
    /* (but a `super(...)`, whose block the calls' own typing already follows) */
    int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1;
    int rs = pn >= 0 ? nt_ref(nt, pn, "rest") : -1, kr = pn >= 0 ? nt_ref(nt, pn, "keyword_rest") : -1;
    const char *rn = rs >= 0 ? nt_str(nt, rs, "name") : NULL, *kn = kr >= 0 ? nt_str(nt, kr, "name") : NULL;
    if (!rn || !kn || !sp_streq(rn, "__anon_rest") || !sp_streq(kn, "__anon_kwrest")) keep[s->class_id] = 1;
  }
}
int an_new_keeps_return(Compiler *c, int ci, int smi) {
  const NodeTable *nt = c->nt;
  AnUtilCaches *au = an_util_caches(c);
  if (au->nkr.busy) return 0;
  if (!au->nkr.keep || au->nkr.nt != nt || au->nkr.count != nt->count || au->nkr.nclasses != c->nclasses ||
      au->nkr.version != nt->version || au->nkr.edits != nt->edits) {
    char *keep = sp_xcalloc((size_t)c->nclasses + 1, 1);
    au->nkr.busy = 1;
    an_new_keeps_walk(c, keep);
    au->nkr.busy = 0;
    free(au->nkr.keep);
    au->nkr.keep = keep;
    au->nkr.nt = nt; au->nkr.count = nt->count; au->nkr.nclasses = c->nclasses;
    au->nkr.version = nt->version; au->nkr.edits = nt->edits;
  }
  int own = c->scopes[smi].class_id;
  return (ci >= 0 && au->nkr.keep[ci]) || (own >= 0 && au->nkr.keep[own]);
}
int is_proc_constant(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_NONE) return 0;
  if (nt_is_const_ref_kind(k)) {
    const char *nm = nt_str(nt, n, "name");
    return nm && sp_streq(nm, "Proc");
  }
  return 0;
}
static int proc_ctor_binds_builtin(Compiler *c, int id);
int is_proc_literal(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode) return 0;
  if (nt_ref(nt, id, "block") < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 && name && (is_proc_constructor(name))) return proc_ctor_binds_builtin(c, id);
  if (recv >= 0 && name && sp_streq(name, "new") && is_proc_constant(nt, recv)) return 1;
  return 0;
}
/* Is version v (a scope, or -1) a def of the program's made for sure where the call runs: not a conditional def's
   dispatcher (cond_lone_disp), which the record answers as possibly made, not made, and whose arms fall back to no
   Kernel method? */
static int proc_ctor_version_sure(Compiler *c, int v) {
  return v >= 0 && v < c->nscopes && c->scopes[v].def_node >= 0 &&
         !nt_pass_flag(c->nt, c->scopes[v].def_node, NT_PF_COND_LONE_DISP);
}
/* Does receiverless `proc { }` or `lambda { }` id bind Kernel's own method, not a def of the program's
   (`def lambda = nil`)? For each self the call runs with (every object, where the tree lists none), the bare-call
   owner names the method (BA_TOP, BA_CLASS) or holds its answer (BA_HELD); the call binds the program's def only
   where the window proves one live at every run of the call (cplan_window_version: a def, or an alias of one, that ran there for sure,
   not one under a condition, nor one that comes after a run) and made for sure (proc_ctor_version_sure). Elsewhere
   Kernel's answers, or the record cannot tell, which keeps the builtin literal. A call the compiler wrote binds it
   (cplan_builtin_call). */
static int proc_ctor_binds_builtin(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  if (cplan_builtin_call(c, id) || !an_user_defines_method_any_side(c, nm)) return 1;
  int sel[64], ns = cplan_bare_selves(c, id, sel, 64);
  if (ns < 0) { sel[0] = cplan_bare_self_at(c, id, -1, -1); ns = 1; }
  for (int j = 0; j < ns; j++) {
    BareKind k = cplan_bare_arm(c, id, sel[j]).kind;
    int cs = bare_self_class_side(sel[j]);
    /* (self's chain: an instance's class, or a class's own side; then the top level's defs, Object's) */
    if ((k == BA_CLASS || k == BA_HELD) && (sel[j] >= 0 || cs >= 0) &&
        proc_ctor_version_sure(c, cplan_window_version(c, id, sel[j] >= 0 ? sel[j] : cs, nm, cs >= 0, CWV_ALIASED)))
      return 0;
    if ((k == BA_TOP || k == BA_HELD) && proc_ctor_version_sure(c, cplan_window_version(c, id, -1, nm, 0, CWV_ALIASED))) return 0;
  }
  return 1;
}
/* `Hash.new { |h, k| ... }`, whose block codegen emits as a bare C function
   taking only the hash and the key (emit_class_new_call). */
static int is_hash_new_block(const NodeTable *nt, int id) {
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  return name && sp_streq(name, "new") && recv >= 0 &&
         nt_kind(nt, recv) == NK_ConstantReadNode &&
         nt_name_is(nt, recv, SYM_HASH_CLS);
}
typedef struct { Compiler *c; const char *hp, *kp; } HashNewFrameCtx;
static NtWalkAction hash_new_body_needs_frame_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  HashNewFrameCtx *u = (HashNewFrameCtx *)ud;
  if (!nt_type(nt, id)) return NT_WALK_SKIP;
  NodeKind ty_k = nt_kind(nt, id);
  if (nt_is_lvar_kind(ty_k)) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !((u->hp && sp_streq(nm, u->hp)) || (u->kp && sp_streq(nm, u->kp)))) return NT_WALK_STOP;
  }
  if (ty_k == NK_LambdaNode) return NT_WALK_STOP;
  /* self, or a bare call on it, in a class method: the receiving class the
     method runs for (`_sp_cls`, where subclasses call it too) is a parameter
     of the method's function, which the bare function never had -- it took the
     instance self alone (#1379); the proc captures the class as it captures
     the instance (ActiveRecord::Base._load_from_sql's `Hash.new do |h, type|
     h[type] = discriminate_class_for_record(inheritance_column => type) end`) */
  if (ty_k == NK_SelfNode || (ty_k == NK_CallNode && nt_ref(nt, id, "receiver") < 0)) {
    Scope *es = comp_scope_of(u->c, id);
    if (es && es->is_cmethod) return NT_WALK_STOP;
  }
  /* a nested default block that stays bare is a function of its own, its
     parameters its own; one that does not is a proc made here */
  if (is_hash_new_block(nt, id))
    return hash_new_block_is_proc(u->c, id) ? NT_WALK_STOP : NT_WALK_SKIP;
  if (ty_k == NK_CallNode && a_proc_create_or_lifted(u->c, id)) return NT_WALK_STOP;
  /* a yield runs the block of the method that made the hash, which only a proc can hold */
  if (ty_k == NK_YieldNode) return NT_WALK_STOP;
  /* (nor has the bare function the block that block_given? asks for) */
  if (ty_k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && nt_str_is(nt, id, "name", "block_given?")) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
static int hash_new_body_needs_frame(Compiler *c, int id, const char *hp, const char *kp) {
  HashNewFrameCtx u = { c, hp, kp };
  return nt_walk_preorder(c->nt, id, hash_new_body_needs_frame_cb, &u);
}
/* A `return` of the default block itself: not one of a def, a lambda, a proc
   or another default block written in it. */
static NtWalkAction hash_new_body_returns_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = (Compiler *)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ReturnNode) return NT_WALK_STOP;
  if (k == NK_DefNode || k == NK_LambdaNode || is_proc_literal(c, id) || is_hash_new_block(nt, id))
    return NT_WALK_SKIP;
  return NT_WALK_CONTINUE;
}
static int hash_new_body_returns(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, hash_new_body_returns_cb, c);
}
/* ...and a `break` of the block itself (not of a loop or a block inside it): the bare function has no break target,
   where a proc with its frame raises as CRuby does */
static NtWalkAction hash_new_body_breaks_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_BreakNode) return NT_WALK_STOP;
  if (k == NK_DefNode || k == NK_LambdaNode || k == NK_BlockNode || k == NK_WhileNode || k == NK_UntilNode ||
      k == NK_ForNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || is_proc_literal(c, id))
    return NT_WALK_SKIP;
  return NT_WALK_CONTINUE;
}
static int hash_new_body_breaks(Compiler *c, int id) {
  return id >= 0 && nt_walk_preorder(c->nt, id, hash_new_body_breaks_cb, c);
}
/* Marks the Hash.new calls written in a def's own statements, with no block,
   lambda or class body between: there the frame that makes the hash is the
   method's. */
static NtWalkAction mark_hash_new_in_def_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_LambdaNode || k == NK_BlockNode || k == NK_ClassNode || k == NK_ModuleNode ||
      k == NK_SingletonClassNode) return NT_WALK_SKIP;
  if (is_hash_new_block(nt, id)) ((char *)ud)[id] = 1;
  return NT_WALK_CONTINUE;
}
static void mark_hash_new_in_def(const NodeTable *nt, int id, char *in_def) {
  nt_walk_preorder(nt, id, mark_hash_new_in_def_cb, in_def);
}
static int hash_new_in_def(Compiler *c, int id) {
  static const Compiler *memo_c; static char *in_def; static int memo_n;
  const NodeTable *nt = c->nt;
  if (memo_c != c || memo_n != nt->count) {
    free(in_def); in_def = sp_xcalloc(nt->count ? nt->count : 1, 1);
    memo_c = c; memo_n = nt->count;
    for (int d = 0; d < nt->count; d++)
      if (nt_kind(nt, d) == NK_DefNode) mark_hash_new_in_def(nt, nt_ref(nt, d, "body"), in_def);
  }
  return in_def[id];
}
/* A `Hash.new { |h, k| ... }` block that is lowered to a real sp_Proc, which
   the hash's default calls through sp_dyn_hash_dproc. The bare function
   declares nothing but the hash and the key: a local the block writes, the
   parameter of an iteration block it runs, an enclosing local it reads, and a
   proc it makes (which captures through cells the function never had) all
   named identifiers it did not declare, and a proc literal's own function was
   written into the middle of it. Those blocks take the proc machinery, the
   way a deferred handler does; a block reading only its two parameters keeps
   the bare function. */
int hash_new_block_is_proc(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!is_hash_new_block(nt, id)) return 0;
  int blk = nt_ref(nt, id, "block");
  /* a `return` leaves the method that made the hash, which only a proc with
     a home can do: in the bare function it ended the block. Taken where the
     hash is made in the method's own frame. */
  if (hash_new_in_def(c, id) && hash_new_body_returns(c, nt_ref(nt, blk, "body"))) return 1;
  if (hash_new_body_breaks(c, nt_ref(nt, blk, "body"))) return 1;
  return hash_new_body_needs_frame(c, nt_ref(nt, blk, "body"),
                                   block_param_name(c, blk, 0), block_param_name(c, blk, 1));
}
/* A block lowered to a REAL sp_Proc by its consumer -- a deferred handler
   (at_exit / Signal.trap, #2836), an ENV block mutator (#2832) or a Hash.new
   default block that needs a frame of its own (hash_new_block_is_proc). These
   need the full proc capture machinery but keep their own call-level
   inference (trap returns the previous handler, not the proc). */
int is_handler_proc_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode) return 0;
  if (nt_ref(nt, id, "block") < 0) return 0;
  if (hash_new_block_is_proc(c, id)) return 1;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name) return 0;
  /* the block of a bare `fork` runs in the child as the proc it is (sp_kernel_fork_blk) */
  if (sp_streq(name, "fork") && recv < 0) return 1;
  if (sp_streq(name, "at_exit") || sp_streq(name, "trap")) {
    if (recv < 0) return 1;
    NodeKind hrk = nt_kind(nt, recv);
    return hrk == NK_ConstantReadNode &&
    nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Signal");
  }
  if (is_select_bang(name) && env_value_recv(c, recv, infer_type(c, recv)))
    return 1;
  return 0;
}
int is_proc_create(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (k == NK_LambdaNode) return 1;
  return is_proc_literal(c, id);
}
/* Is proc literal `create` (is_proc_create) a lambda, binding its
   arguments strictly: `->(a) { }` or `lambda { |a| }`? */
int is_lambda_create(Compiler *c, int create) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, create, "name");
  return nt_kind(nt, create) == NK_LambdaNode || (cn && is_lambda_constructor(cn));
}
/* Unify the value types of `return <expr>` nodes lexically inside a proc body,
   without descending into a nested scope (a def/class/module, or a nested block
   or lambda -- whose returns are their own or non-local). Used to widen a proc
   whose paths return different types to TY_POLY, so the .call site reads the
   boxed return slot instead of trusting one path's scalar type. In a lambda
   (`lam`), a nested proc's `return` leaves the lambda, so it folds in too. */
static TyKind proc_interior_return_ty(Compiler *c, int node, int lam) {
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, node);
  if (ty_k == NK_NONE) return TY_UNKNOWN;
  if (ty_k == NK_ReturnNode) {
    TyKind t = return_node_type(c, node);
    int n = 0, args = nt_ref(nt, node, "arguments");
    const int *a = args >= 0 ? nt_arr(nt, args, "arguments", &n) : NULL;
    return t == TY_UNKNOWN && n == 1 ? an_jump_value_ty(c, a[0]) : t;
  }
  /* A nested def/class/module/lambda owns its own returns; stop there. A plain
     block is return-transparent -- a `return` lexically inside a `do..end`
     block returns non-locally from the enclosing proc/lambda, so its type must
     fold in (#3241). A block that IS a nested proc literal's block owns its own
     frame, so it is not descended into, but in a lambda only a nested lambda's. */
  if (ty_k == NK_DefNode || ty_k == NK_ClassNode ||
      ty_k == NK_ModuleNode || ty_k == NK_LambdaNode) return TY_UNKNOWN;
  TyKind r = TY_UNKNOWN;
  int nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++) {
    int ch = nt_ref_at(nt, node, i);
    if (ch >= 0 && nt_kind(nt, ch) == NK_BlockNode && is_proc_literal(c, node) &&
        (!lam || is_lambda_create(c, node))) continue;   /* a nested proc's own block */
    TyKind s = proc_interior_return_ty(c, ch, lam);
    if (s != TY_UNKNOWN) r = (r == TY_UNKNOWN) ? s : ty_unify(r, s);
  }
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, node, i, &n);
    for (int k = 0; k < n; k++) {
      TyKind s = proc_interior_return_ty(c, ids[k], lam);
      if (s != TY_UNKNOWN) r = (r == TY_UNKNOWN) ? s : ty_unify(r, s);
    }
  }
  return r;
}
static TyKind proc_body_ret_of(Compiler *c, int body, int lam);
TyKind proc_node_ret(Compiler *c, int create) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, create);
  int body;
  if (k == NK_LambdaNode) body = nt_ref(nt, create, "body");
  else {
    int blk = nt_ref(nt, create, "block");
    /* `Proc.new(&b)` / `proc(&b)`: no body of its own -- the value is the
       forwarded proc, whose return is unknowable here (a block param's
       actual block lives at the caller). TY_UNKNOWN maps to the boxed poly
       return at the .call site instead of a silent nil. */
    if (nt_call_has_block_arg(nt, create))
      return TY_UNKNOWN;
    body = blk >= 0 ? nt_ref(nt, blk, "body") : -1;
  }
  return proc_body_ret_of(c, body, is_lambda_create(c, create));
}
/* What the body of a proc answers, over each of its exits; lam: a lambda's or a method's, which a nested proc's
   `return` leaves */
static TyKind proc_body_ret_of(Compiler *c, int body, int lam) {
  const NodeTable *nt = c->nt;
  if (body < 0) return TY_NIL;
  int bn = 0;
  const int *bb = nt_arr(nt, body, "body", &bn);
  if (bn <= 0) return TY_NIL;
  /* An explicit `return <expr>` tail is a ReturnNode, which infer_type does not
     value-type -- type the proc by the returned expression so the call site and
     the body's return channel agree (otherwise the value is silently lost). */
  int tail = bb[bn - 1];
  NodeKind tk = nt_kind(nt, tail);
  TyKind tail_ty = (tk == NK_ReturnNode) ? return_node_type(c, tail)
                                                        : infer_type(c, tail);
  /* Widen to the unification of every exit's type: a proc returning different
     types on different paths (`return "x" if c; n`) must be POLY so the .call
     site reads the boxed slot rather than mis-unboxing one path's scalar type
     (silent-wrong under the universal boxed return ABI). A block-level `next`/
     `break <expr>` carries a value out of the proc too (loop-bound ones bind to
     the loop, not the proc -- ie_block_break_next_ty stops at nested loops and
     scopes), so fold their types in as well. */
  TyKind ir = proc_interior_return_ty(c, body, lam);
  TyKind bnt = ie_block_break_next_ty(c, body);
  if (bnt != TY_UNKNOWN) ir = (ir == TY_UNKNOWN) ? bnt : ty_unify(ir, bnt);
  /* An empty `[]` / `{}` a `next` hands types no kind of its own, so the
     join above dropped it: beside a nil or a value of another kind it is a
     container all the same (block_next_value_ty answers one where the
     join did not), and the proc answers it boxed. */
  TyKind enx = block_next_value_ty(c, body);
  if (enx != TY_UNKNOWN && enx != bnt && (ty_is_array(enx) || ty_is_hash(enx) || enx == TY_POLY))
    return TY_POLY;
  if (ir != TY_UNKNOWN && tail_ty != TY_UNKNOWN && ir != tail_ty)
    return ty_unify(tail_ty, ir);
  return tail_ty;
}
TyKind curry_body_ret(Compiler *c, int body) {
  const int *pm = body >= 0 ? comp_parent_map(c) : NULL;
  int fn = pm ? pm[body] : -1;
  int call = fn >= 0 && nt_kind(c->nt, fn) == NK_BlockNode ? pm[fn] : -1;
  TyKind t = proc_body_ret_of(c, body, call < 0 || is_lambda_create(c, call));
  return t == TY_INT && !int_body_never_nil(c, body) ? TY_POLY : t;
}
static TyKind proc_ret_read(Compiler *c, int node);
/* (a Bignum a proc answers may be nil, which a Bignum slot reads back as a number: the call is boxed) */
TyKind proc_ret_of(Compiler *c, int node) {
  TyKind t = proc_ret_read(c, node);
  return t == TY_BIGINT ? TY_POLY : t;
}
static TyKind proc_ret_read(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NONE) return TY_UNKNOWN;
  /* unwrap `(expr)` so `(f << g).call` sees the composition node */
  if (k == NK_ParenthesesNode) {
    int body = nt_ref(nt, node, "body");
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    return bn == 1 ? proc_ret_of(c, bb[0]) : TY_UNKNOWN;
  }
  if (k == NK_LambdaNode || is_proc_literal(c, node)) return proc_node_ret(c, node);
  if (k == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, node);
    LocalVar *lv = scope_local(s, nt_str(nt, node, "name"));
    return lv ? (TyKind)lv->proc_ret : TY_UNKNOWN;
  }
  /* `c ? ->{ 1 } : ->{ {} }`: either arm's proc, so the join of what the
     two answer. Unknown, the value was left out of the join its local and
     the parameters it reaches make, and a call of it was read at the type
     the other procs answer. */
  if (k == NK_IfNode || k == NK_UnlessNode) {
    int arms[2] = { nt_ref(nt, node, "statements"), -1 };
    int sub = nt_ref(nt, node, k == NK_IfNode ? "subsequent" : "else_clause");
    if (sub >= 0) arms[1] = nt_kind(nt, sub) == NK_ElseNode ? nt_ref(nt, sub, "statements") : sub;
    TyKind r = TY_UNKNOWN;
    for (int i = 0; i < 2; i++) {
      int a = arms[i];
      if (a >= 0 && nt_kind(nt, a) == NK_StatementsNode) {
        int bn = 0; const int *bb = nt_arr(nt, a, "body", &bn);
        a = bn > 0 ? bb[bn - 1] : -1;
      }
      if (a < 0 || infer_type(c, a) != TY_PROC) return TY_UNKNOWN;   /* (nil or another value: not only procs) */
      TyKind ar = proc_ret_of(c, a);
      if (ar == TY_UNKNOWN) return TY_UNKNOWN;
      r = i == 0 ? ar : ty_unify(r, ar);
    }
    return r;
  }
  if (k == NK_CallNode) {
    /* a method call that returns a proc -> the callee's recorded proc return */
    int recv = nt_ref(nt, node, "receiver");
    const char *name = nt_str(nt, node, "name");
    /* Hash#to_proc: the proc maps a key to the hash's value type. */
    if (recv >= 0 && name && sp_streq(name, "to_proc")) {
      TyKind rt = infer_type(c, recv);
      if (ty_is_hash(rt)) return ty_hash_val(rt);
    }
    /* proc << proc / proc >> proc: the composed call returns the OUTER proc's
       value (f<<g outer=f; f>>g outer=g). */
    if (recv >= 0 && name && infer_type(c, recv) == TY_PROC) {
      int an; const int *av = nt_call_args(nt, node, &an);
      if (an == 1 && infer_type(c, av[0]) == TY_PROC) {
        if (sp_streq(name, "<<")) return proc_ret_of(c, recv);
        if (sp_streq(name, ">>")) return proc_ret_of(c, av[0]);
      }
    }
    int mi = -1;
    if (recv < 0) mi = comp_self_call_mi(c, node, name);
else {
      TyKind rt = infer_type(c, recv);
      if (ty_is_object(rt)) mi = call_target(c, node, ty_object_class(rt), name, 0, NULL);
    }
    if (mi >= 0) return (TyKind)c->scopes[mi].ret_proc_ret;
  }
  return TY_UNKNOWN;
}
/* Resolve a RECEIVERLESS call to the user method it lands in, or -1.
   Ruby resolves it against the enclosing definition's self: a class method
   against the singleton chain, an instance method against the instance chain.
   A top-level `def` is a private method on Object, so it sits at the BOTTOM of
   every ancestry and is the last thing to try. Several passes asked for the
   free functions FIRST, so a same-named top-level def stood in for the real
   callee -- and since it is typed by its own body, the real callee's
   parameters never saw the call's argument types (#4106, #4130). */
/* The instance method a class's own self reaches by `name`, or -1: a class
   is an instance of Class, so of the instance methods on its chain only one
   Object, BasicObject, Kernel, Module or Class gives it is the class's; the
   rest (an included module's, the class's own) are its instances'. Asked
   for call `call` (call_target). */
int comp_class_self_inst_mi(Compiler *c, int call, int class_id, const char *name) {
  static const char *const OBJ_SIDE[] = { "Object", "BasicObject", "Kernel", "Module", "Class", NULL };
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, call, class_id, name, 0, &ml);
  return mi >= 0 && ml.def_class >= 0 && c->classes[ml.def_class].name && str_in(c->classes[ml.def_class].name, OBJ_SIDE) ? mi : -1;
}
/* See compiler.h. A builtins/ file's helper is known by its def's stamp
   (node_bi) and its name, a desugar's copy by the mark the desugar sets on
   it: a copy of a program's own Integer or Enumerable method has no stamp,
   and its name is one the program could have written. */
int comp_scope_is_private_helper(Compiler *c, int si) {
  const Scope *s = si >= 0 && si < c->nscopes ? &c->scopes[si] : NULL;
  if (!s || !s->name || s->def_node < 0) return 0;
  if (nt_pass_flag(c->nt, s->def_node, NT_PF_PRIVATE_HELPER)) return 1;
  return comp_scope_is_prelude(c, si) && is_builtin_helper_name(s->name);
}
/* See compiler.h. */
int comp_scope_is_prelude(Compiler *c, int si) {
  const Scope *s = si >= 0 && si < c->nscopes ? &c->scopes[si] : NULL;
  return s && s->def_node >= 0 && nt_int(c->nt, s->def_node, "node_bi", 0) != 0;
}
int comp_name_is_private_helper(Compiler *c, const char *m) {
  if (!m || m[0] != '_' || m[1] != '_') return 0;
  int helper = 0;
  for (int s = an_scopes_named_first(c, m); s >= 0; s = an_scopes_named_next(c, m, s)) {
    if (!comp_scope_is_private_helper(c, s)) return 0;
    helper = 1;
  }
  return helper;
}
/* See compiler.h. The method an instance of `cid` reaches by `m` (its
   chain, then the top-level def every object has as a private method),
   for `cid` < 0 the top-level def alone: one name can be a builtin's
   helper on one class (ThreadGroup's `__remove`) and a program's method on
   another, so the answer is the resolved method's, not the name's. */
int comp_method_is_private_helper(Compiler *c, int cid, const char *m) {
  /* (or the to_ary desugar_missing_to_ary makes, which the conversions reach as any other) */
  if (m && cid >= 0 && sp_streq(m, "to_ary")) {
    int ami = call_target(c, -1, cid, m, 0, NULL), d = ami >= 0 ? c->scopes[ami].def_node : -1;
    return d >= 0 && nt_int(c->nt, d, "missing_to_ary", 0);
  }
  if (!m || m[0] != '_' || m[1] != '_') return 0;
  /* the member an instance reaches: a reader the program declares nearer
     than the helper is its own (call_target) */
  MethodLookup ml = { .def_class = -1 };
  int mi = cid >= 0 ? call_target(c, -1, cid, m, 0, &ml) : -1;
  if (ml.kind == ML_ATTR) return 0;
  for (int s = mi < 0 ? an_scopes_named_first(c, m) : -1; s >= 0 && mi < 0; s = an_scopes_named_next(c, m, s))
    if (c->scopes[s].class_id < 0 && !c->scopes[s].is_cmethod && !c->scopes[s].is_proc_form) mi = s;
  return comp_scope_is_private_helper(c, mi);
}
/* Compiler-synthesized methods that must stay invisible to reflection
   (respond_to?, methods, instance_methods, method_defined?) and to a send
   with a computed name: they are implementation detail with no CRuby
   counterpart. Matched by exact name, or by the definition's mark, so a
   user-defined `__foo` stays visible. */
/* Is scope si, named m, the method a define_method or
   define_singleton_method call makes (its def_node, a parsed call), named
   by that call: its first argument a Symbol or String literal of m? */
static int dm_names_scope(Compiler *c, int si, const char *m) {
  const NodeTable *nt = c->nt;
  int d = c->scopes[si].def_node;
  if (d < 0 || d >= c->parsed_nodes || nt_kind(nt, d) != NK_CallNode) return 0;
  const char *cn = nt_str(nt, d, "name");
  if (!cn || !(sp_streq(cn, "define_method") || sp_streq(cn, "define_singleton_method"))) return 0;
  int an = 0; const int *av = nt_call_args(nt, d, &an);
  if (an < 1 || !av) return 0;
  NodeKind k = nt_kind(nt, av[0]);
  if (k == NK_SymbolNode || k == NK_StringNode) {
    const char *v = nt_str(nt, av[0], "unescaped");
    if (!v) v = nt_str(nt, av[0], k == NK_SymbolNode ? "value" : "content");
    return v && sp_streq(v, m);
  }
  return 0;
}
/* Is m the name of a scope the compiler wrote, a C extension's call stub
   (`def __cext_dispatch_0`) or the detached code's, and of no def of the
   program's? */
static int name_is_compiler_scope(Compiler *c, const char *m) {
  int found = 0;
  if (m[0] != '_' || m[1] != '_') return 0;
  for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si)) {
    const Scope *s = &c->scopes[si];
    if (!scope_is_detached(s) && (s->def_node < 0 || !nt_int(c->nt, s->def_node, "cext_stub", 0))) return 0;
    found = 1;
  }
  /* (a program's alias of such a name is the program's) */
  for (int k = 0; found && k < c->nclasses; k++)
    for (int a = 0; a < c->classes[k].naliases; a++)
      if (c->classes[k].alias_new[a] && sp_streq(c->classes[k].alias_new[a], m)) return 0;
  return found;
}
/* The name a method shows: a copy of a top-level def (tpo_copies) has the def's */
const char *tpo_shown_name(const char *m) { return m && strncmp(m, "__main ", 7) == 0 ? m + 7 : m; }
int name_is_synth_method(Compiler *c, const char *m) {
  if (!m) return 0;
  if (name_is_compiler_scope(c, m)) return 1;
  /* the compiler's spaced names below (`__noarg to_s`, `__bind x`, `__smiv
     x=`, ...): no `def` can spell one, a define_method can, and the method
     that call makes is the program's (dm_names_scope) */
  if (strchr(m, ' '))
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (dm_names_scope(c, si, m)) return 0;
  if (comp_name_is_private_helper(c, m)) return 1;
  if (sp_streq(m, "__enum_to_a")) return 1;
  /* (spaced as the names below are) */
  if (sp_streq(m, MISSING_TO_STR_NAME)) return 1;
  /* a class's copy of its initialize as a method, for its own calls of it
     (desugar_explicit_initialize_calls) */
  if (sp_streq(m, "__spinel_reinit")) return 1;
  /* `__noarg inspect` / `__noarg to_s`: the no-argument siblings of an
     inspect / to_s whose parameters are all optional
     (desugar_noarg_display_wrappers); the space is no `def`'s, so a method
     the program names `__noarg_inspect` is its own */
  if (strncmp(m, "__noarg ", 8) == 0) return 1;
  /* `__main x`: the copy of top-level def x that main's own calls run (tpo_copies), spaced as __noarg is */
  if (strncmp(m, "__main ", 7) == 0) return 1;
  /* `__bind x`: the method a bind_call of an attr accessor's
     instance_method calls (desugar_bind_attr_helpers), spaced as __noarg is */
  if (strncmp(m, "__bind ", 7) == 0) return 1;
  /* `__smiv x=`: a Struct's writer of the ivar beside member x, a
     multiple assignment's target in its methods (desugar_struct_member_ivars) */
  if (strncmp(m, "__smiv ", 7) == 0) return 1;
  /* `__mm a` / `__rtm a`: a method_missing Method's target and its
     respond_to_missing? test (desugar_missing_method_obj), spaced too */
  if (strncmp(m, "__mm ", 5) == 0 || strncmp(m, "__rtm ", 6) == 0) return 1;
  /* `__mmc to_int`: a conversion method_missing answers (desugar_conv_method_missing), spaced too */
  if (strncmp(m, "__mmc ", 6) == 0) return 1;
  /* `__kern test a` and its kin: a Kernel guard's test and else arm, made
     once per holder and name (ver_kernel_guards), spaced too */
  if (strncmp(m, "__kern ", 7) == 0) return 1;
  /* `__inc <n> <name>`: the shadow copy of an included module's method, kept
     so an override can reach it through super (#3738); a name no such copy
     has, as `__inc foo`, is the program's own */
  if (comp_name_is_shadow_copy(c, m, SHADOW_INC)) return 1;
  if (comp_name_is_shadow_copy(c, m, SHADOW_PREP)) return 1;
  /* `__spinel_civget_x` and its kin: the class methods that read and write
     a class's instance variable x for code outside its body, known by the
     mark on their DefNode (civ_ensure_accessor), so a method the program
     names so is its own */
  if (is_class_ivar_accessor_name(m)) {
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (c->scopes[si].def_node >= 0 && nt_int(c->nt, c->scopes[si].def_node, "civ_accessor", 0)) return 1;
  }
  /* the class method a run-time site's block statements move to
     (cn_rt_body), known by the mark on its DefNode */
  if (sp_streq(m, RT_BODY_METHOD_NAME))
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (c->scopes[si].def_node >= 0 && nt_int(c->nt, c->scopes[si].def_node, "rt_body_def", 0)) return 1;
  /* the second name of a class's own class_eval (desugar_own_class_eval) */
  if (strncmp(m, "__spinel_own_", 13) == 0) return 1;
  /* the two methods a block of definitions given to a class method becomes (desugar_block_to_class_eval) */
  if (strncmp(m, "__spinel_btb_", 13) == 0 || strncmp(m, "__spinel_btc_", 13) == 0) return 1;
  /* the method a hook block's def moves to (desugar_hook_defs), known by the
     mark on its DefNode */
  if (strncmp(m, "__spinel_hd_", 12) == 0)
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (c->scopes[si].def_node >= 0 && nt_int(c->nt, c->scopes[si].def_node, "hook_def_method", 0)) return 1;
  /* the streaming Enumerable helpers (synth_enum_stream), known by the mark
     on their DefNode */
  if (strncmp(m, "__enum_s_", 9) == 0)
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (c->scopes[si].def_node >= 0 && nt_int(c->nt, c->scopes[si].def_node, "enum_stream", 0)) return 1;
  /* `m#pf`, the proc-form clone of a yielding method, and the compiler's
     other names with a `#`: no `def` can spell one. A define_method can
     (`define_method(:"test_a#b")`): a method whose scope a define_method
     call of that literal name makes is the program's (dm_names_scope) */
  if (strchr(m, '#')) {
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (dm_names_scope(c, si, m)) return 0;
    return 1;
  }
  /* `__bam_<id>`: synthesized wrapper for a builtin/accessor Method object
     (desugar_builtin_method_obj), known by the bam_sym mark on its DefNode */
  if (strncmp(m, "__bam_", 6) == 0) {
    for (int si = an_scopes_named_first(c, m); si >= 0; si = an_scopes_named_next(c, m, si))
      if (c->scopes[si].def_node >= 0 && nt_str(c->nt, c->scopes[si].def_node, "bam_sym")) return 1;
  }
  /* a parameter default moved into a method of its own
     (desugar_recursive_param_defaults, #4900): known by the mark on its
     DefNode rather than its name, which the desugar picks so that no method
     the program defines has it */
  if (strncmp(m, "__sp_default_", 13) != 0) return 0;
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->def_node >= 0 && s->name && sp_streq(s->name, m) &&
        nt_int(c->nt, s->def_node, "default_helper", 0)) return 1;
  }
  return 0;
}

int comp_self_call_mi(Compiler *c, int id, const char *name) {
  if (!name || nt_int(c->nt, id, "kernel_recv", 0)) return -1;
  Scope *self = comp_scope_of(c, id);
  int mi = -1;
  if (self && self->class_id >= 0) {
    /* inside a class method self IS the class, so a bare call reaches sibling
       class methods, not the class's instance methods; inside an instance
       method it does not reach class methods */
    if (self->is_cmethod) {
      mi = call_target(c, id, self->class_id, name, CT_CMETHOD, NULL);
      if (mi < 0) mi = comp_class_self_inst_mi(c, id, self->class_id, name);
    }
    else {
      mi = call_target(c, id, self->class_id, name, 0, NULL);
      /* (the class's own attr reader answers ahead of a top-level def) */
      if (mi < 0 && call_attr_target(c, id, self->class_id, name, 0, NULL)) return -1;
    }
  }
  /* in a class or module body self is that class object too: its class
     methods first, as inside one of them */
  else {
    int bk = self_class_body(c, id);
    if (bk >= 0 && bk < c->nclasses && c->classes[bk].name) {
      mi = call_target(c, id, bk, name, CT_CMETHOD, NULL);
      if (mi < 0) mi = comp_class_self_inst_mi(c, id, bk, name);
    }
  }
  /* a block an instance_eval runs on another class has that class's self: the lexical class's own method is not self's
     (CRuby raises NoMethodError, or runs Kernel's function of the name), so the receiver class's answers, then the
     top-level defs; ie_class_of is -1 for any other block, and the class's chain asked above holds */
  int iec = mi >= 0 && c->scopes[mi].class_id >= 0 ? ie_class_of(c, id) : -1;
  if (iec >= 0) mi = call_target(c, id, iec, name, 0, NULL);
  /* (and so does one written where self has no class of the program's, at the top level, whose own methods are
     the top-level defs: the receiver class's method first) */
  else if (mi < 0 && (iec = ie_class_of(c, id)) >= 0) mi = call_target(c, id, iec, name, 0, NULL);
  else if (mi >= 0 && c->scopes[mi].class_id >= 0 && ie_rebound_node(c, id)) mi = -1;
  /* (an undef on the chain of self's class below Object: call_target has asked the top level's and Object's with it) */
  int uk = iec >= 0 ? iec : self && !self->is_cmethod ? self->class_id : -1;
  if (mi < 0 && uk >= 0 && cplan_undef_stops_object(c, id, uk, name)) return -1;
  if (mi < 0) {
    MethodLookup tl = { .def_class = -1 };
    mi = call_target(c, id, -1, name, CT_TOP, &tl);
    /* (Object's method answers the call on main, ML_OBJECT: Object's entry of the name, where the top-level def and
       an undef in Object are its versions, binds it with main as self) */
    int oc = comp_core_class(c, CORE_OBJECT);
    if (mi < 0 && tl.kind == ML_OBJECT && oc >= 0 && (!self || self->class_id < 0) && !(self && self->is_cmethod)) {
      int om = call_target(c, id, oc, name, 0, NULL);
      if (om >= 0 && ((c->scopes[om].entry && c->scopes[om].class_id == oc) || c->scopes[om].class_id < 0)) mi = om;
    }
  }
  return mi;
}

/* See compiler.h. */
int send_class_owns(Compiler *c, int call, int recv, int k, const char *name) {
  if (c->classes[k].is_native_class || cls_fact_excludes_class_value(c, recv, k)) return 0;
  /* (a remove_method took it: the lookup goes on past the class. After an undef it ends there) */
  int gone = cplan_sg_cm_absent_at(c, call, k, name, 0);
  if (gone == 1) return 0;
  if (call_target(c, call, k, name, CT_CMETHOD, NULL) >= 0) return 1;
  const char *wb = setter_base(name);
  for (int a = k; a >= 0; a = c->classes[a].parent)
    if ((wb ? comp_is_sg_writer(&c->classes[a], wb) : comp_is_sg_reader(&c->classes[a], name)) &&
        (gone == 2 || !cplan_sg_accessor_gone_at(c, call, a, name))) return 1;
  return 0;
}
/* May some class of the program own the name, whatever the receiver holds? The tables' answer, the same for every class
   asked: 0 where no class's chain has a class method of it, no class an accessor, and no pin gives the call one. Every
   send of a boxed receiver asks each class send_class_owns, and most of their names are of none. */
static int send_name_on_a_class(Compiler *c, int call, const char *name) {
  int n;
  comp_name_responders(c, name, 1, &n);
  if (n != 0 || cplan_pinned(c, call)) return 1;
  const char *wb = setter_base(name);
  for (int k = 0; k < c->nclasses; k++)
    if (wb ? comp_is_sg_writer(&c->classes[k], wb) : comp_is_sg_reader(&c->classes[k], name)) return 1;
  return 0;
}
/* See compiler.h. */
int send_classes_own(Compiler *c, int call, int recv, const char *name) {
  int own = 0, lack = 0;
  if (!send_name_on_a_class(c, call, name)) return 0;
  for (int k = 0; k < c->nclasses && !(own && lack); k++) {
    if (send_class_owns(c, call, recv, k, name)) own = 1;
    else if (!lack && !c->classes[k].is_native_class && !cls_fact_excludes_class_value(c, recv, k)) lack = 1;
  }
  return !own ? 0 : lack ? 1 : 2;
}
/* ...is it not 0? */
static int send_some_class_owns(Compiler *c, int call, int recv, const char *name) {
  if (!send_name_on_a_class(c, call, name)) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (send_class_owns(c, call, recv, k, name)) return 1;
  return 0;
}
/* `class NilClass; def foo` before `nil.send(:foo)`: the reopened class's method comes before Object's private
   top-level def of the same name. bc is the receiver's builtin class. The walk goes up bc's builtin ancestors
   (Integer, Numeric, Comparable) to Object. A reopening of a class below bc does not count: an Exception value can
   be of any exception class, so only a reopening of Exception itself answers for every value. An undef of the name
   on the way stops the walk: the send then keeps the top-level def, as before. */
/* The def d stands in a parsed `class X` body: no block, lambda, method or `class << self` body holds it there.
   Spinel turns a `class_eval` block into a class body before this runs and does not keep the `if`, the block or the
   lambda around the call. That class node is made after the defs it holds, where a parsed class comes before them. */
static int def_in_parsed_class_body(Compiler *c, int d) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par || d < 0 || d >= nt->count || par[d] < 0) return 0;
  int p = par[d], g = 0;
  for (; p >= 0 && g < 4096 && nt_kind(nt, p) != NK_ClassNode; p = par[p], g++) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_BlockNode || pk == NK_LambdaNode || pk == NK_DefNode || pk == NK_SingletonClassNode) return 0;
  }
  return p >= 0 && nt_kind(nt, p) == NK_ClassNode && p < d;
}

static int send_reopen_owns(Compiler *c, int call, const char *bc, const char *name) {
  for (int i = 0; builtin_ancestor_at(bc, i); i++) {
    const char *an = builtin_ancestor_at(bc, i);
    if (sp_streq(an, "Object") || sp_streq(an, "Kernel") || sp_streq(an, "BasicObject")) break;
    int k = comp_builtin_class_named(c, an);
    if (k < 0) continue;
    if (cplan_undefined(c, k, 0, name)) return 0;
    /* (the def must be made before the send may first run, in a parsed class body: a def later in the same
       block, one under a condition, or one in a `class_eval` block leaves the top-level def as the answer) */
    int mi = call_target(c, call, k, name, 0, NULL);
    if (mi >= 0) {
      int d = c->scopes[mi].def_node;
      /* (a `super` in that method keeps the top-level def too: the send's plan does not follow the chain above it) */
      return d >= 0 && !scope_calls_super(c, mi) && def_in_parsed_class_body(c, d) && elab_def_before_call(c, call, d);
    }
  }
  return 0;
}

int send_blind_recv_owns(Compiler *c, int call, int recv, TyKind srt, const char *name) {
  MethodLookup ml = { .def_class = -1 };
  if (ty_is_object(srt)) {
    int k = ty_object_class(srt);
    if (call_answers(c, call, k, name, 0, &ml) || class_is_blank_slate(c, k)) return 1;   /* (a blank slate has no method of Object's) */
    /* (a descendant's own method of the name answers an instance of it, `class Ints < Base; def flags`: the call
       dispatches on the receiver's class, the top-level def its default, where the plan makes that switch:
       cplan_recv_root_override, which takes no private override, a singleton class's. Not a Kernel function's
       name, whose send keeps its own split, a nil receiver's arm among them) */
    if (!kernel_private_method(name) && !is_kernel_module_function(name)) {
      int tmi = call_target(c, call, -1, name, CT_TOP, NULL);
      if (tmi >= 0 && c->scopes[tmi].class_id < 0 && !c->scopes[tmi].is_cmethod && !c->scopes[tmi].yields &&
          cplan_recv_root_override(c, call, k, tmi)) return 1;
    }
    /* a package's native class answers by its bindings (StringIO#gets),
       ahead of Kernel's private function of the name */
    int nb = comp_native_binding_class(c, k, name);
    return nb >= 0 && comp_native_method_find(c, nb, name, 0, 0) >= 0;
  }
  /* a class named by a constant (or `self.class`): its own class methods
     come before Object's private top-level def */
  NodeKind rk = nt_kind(c->nt, recv);
  int ci = nt_is_const_ref_kind(rk)
           ? const_node_class_index(c, recv) : self_class_static_ci(c, recv);
  if (ci >= 0 && call_target(c, call, ci, name, CT_CMETHOD, NULL) >= 0) return 1;
  /* then Class's and Module's own (the Class rows), which stand before
     Object's methods, a top-level def among them */
  if (srt == TY_CLASS) {
    int an = nt_ref(c->nt, call, "arguments"), ac = 0;
    if (an >= 0) nt_arr(c->nt, an, "arguments", &ac);
    const BuiltinOp *row = bop_find(TY_CLASS, name, ac, nt_ref(c->nt, call, "block") >= 0);
    if (row && !(row->flags & BOPF_BASIC_OBJECT) && (!(row->flags & BOPF_CLASS_ONLY) || cplan_recv_class(c, call, recv))) return 1;
  }
  /* (where only some class it may hold has the method: a boxed value takes the split's test, emit_send_blind, and an
     unboxed class is boxed for it, desugar_send_class_recv) */
  if ((srt == TY_POLY || (srt == TY_CLASS && ci < 0)) && send_some_class_owns(c, call, recv, name)) return 1;
  if (srt == TY_POLY) {
    /* any class's chain, from the by-name lists while the chain memo can
       be trusted, class by class otherwise */
    int nr;
    comp_name_responders(c, name, 0, &nr);
    if (nr > 0) return 1;
    /* a builtin value's own method (`v.send(:to_s)` on an Integer) comes
       before Object's private top-level def too: the call dispatches at
       run time, the def its fallback (send_fallback). A predicate's call
       is typed a bool, so it has no boxed split for the fallback: it stays
       as it was */
    size_t nl = strlen(name);
    if (nl && name[nl - 1] != '?' && (builtin_name_below_object(name) || bop_below_object_answers(name)) &&
        cplan_send_split_owners(c, recv, name, NULL, 0) > 0) return 1;
    if (nr == 0) return comp_name_reader_any(c, name);
    for (int k = 0; k < c->nclasses; k++)
      if (call_answers(c, call, k, name, 0, &ml)) return 1;
    return 0;
  }
  if (srt == TY_BOOL) {
    if (builtin_answers_ahead_of("TrueClass", name, "Object") || builtin_answers_ahead_of("FalseClass", name, "Object"))
      return 1;
    /* A reopened TrueClass answers only for true. A literal receiver has one class. Any other bool value
       needs the method in both classes, or the send of the other value keeps the top-level def. */
    NodeKind bk = nt_kind(c->nt, recv);
    int t = bk != NK_FalseNode && send_reopen_owns(c, call, "TrueClass", name);
    int f = bk != NK_TrueNode && send_reopen_owns(c, call, "FalseClass", name);
    return bk == NK_TrueNode ? t : bk == NK_FalseNode ? f : t && f;
  }
  if (srt == TY_CLASS) return 0;
  int core = core_of_type(srt);
  const char *bc = srt == TY_IO ? "IO" : core >= 0 ? core_class_name(core) : NULL;
  if (!bc) return 0;
  if (builtin_answers_ahead_of(bc, name, "Object")) return 1;
  /* A receiver whose type keeps nil as a NULL pointer with no nil fact (an Exception: `$!`, a rescue variable that
     was never set) may always be nil. It keeps the top-level def: the send has no split for nil, so nil would get
     the reopened class's method and raise NoMethodError. */
  const TyTraits *tr = ty_traits_of(srt);
  if (tr && tr->null_is_nil && !nil_fact_tracked(srt)) return 0;
  /* (so does an Integer or a Float that may be nil, `[1].find { }`: its may-nil form comes from its type, the same in
     both passes, and nil has no method of a reopened Numeric) */
  if (!nil_fact_tracked(srt) && repr_of(c, recv).may_nil) return 0;
  /* A String, Symbol, Array or Hash keeps nil as a nil fact that the analysis refines between its passes. So only a
     receiver that is never nil by its form takes the reopened class's method: a literal, or self (`"a".send(:m)`,
     `[1].send(:m)`). Any other one, `a.find { }.send(:m)`, keeps the top-level def, as before. */
  if (nil_fact_tracked(srt)) {
    NodeKind rk2 = nt_kind(c->nt, recv);
    if (rk2 != NK_StringNode && rk2 != NK_InterpolatedStringNode && rk2 != NK_SymbolNode && rk2 != NK_ArrayNode &&
        rk2 != NK_HashNode && rk2 != NK_RegularExpressionNode && rk2 != NK_InterpolatedRegularExpressionNode &&
        rk2 != NK_SelfNode) return 0;
  }
  return send_reopen_owns(c, call, bc, name);
}

/* A receiverless call directly in a class body is sent to the class. */
int comp_cbody_call_mi(Compiler *c, int id, const char *name) {
  Scope *s = comp_scope_of(c, id);
  int body = self_class_body(c, id);
  if (!name || (s && s->name) || body < 0) return -1;
  return call_target(c, id, body, name, CT_CMETHOD, NULL);
}

TyKind proc_call_ret(Compiler *c, int recv) {
  TyKind r = proc_ret_of(c, recv);
  if (r == TY_UNKNOWN && g_infer_optimistic) return TY_UNKNOWN;
  return r == TY_UNKNOWN ? TY_POLY : r;
}

/* The symbol-name argument of a `method(:sym)` call, or NULL. */
const char *method_sym_arg(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  /* <method>.super_method names the same method (in the parent class) */
  if (node >= 0 && nt_kind(nt, node) == NK_CallNode && nt_name_is(nt, node, SYM_SUPER_METHOD)) {
    int imn = method_recv_node(c, nt_ref(nt, node, "receiver"));
    return imn >= 0 ? method_sym_arg(c, imn) : NULL;
  }
  int an; const int *av = nt_call_args(nt, node, &an);
  return an ? vis_arg_name(nt, av[0]) : NULL;
}

/* Does call node's receiver hold an object whose class's chain has a
   program def of `method` (an instance method the program wrote, not the
   builtin's) that the call meets: the plan's target of the call
   (call_target), so a def made after the call does not answer it? Only a
   receiver typed as one object class is asked, or no receiver in an
   instance method, whose self is an object of its class. */
int method_user_override_recv(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, node, "receiver"), k, cm = 0;
  /* the arm a boxed receiver's split gives the program's method
     (bam_split_user_method) */
  if (nt_int(nt, node, "user_method_call", 0)) return 1;
  if (recv < 0) {
    int s = c->nscope && node < c->node_cap ? c->nscope[node] : -1;
    if (s <= 0 || s >= c->nscopes) return 0;
    k = comp_scope_own_class(c, s, &cm);
    if (c->scopes[s].is_module_function) return 0;
  }
  else {
    TyKind rt = comp_ntype(c, recv);
    if (!ty_is_object(rt)) return 0;
    k = ty_object_class(rt);
  }
  if (k < 0 || k >= c->nclasses) return 0;
  /* (in a class method self is the class: a `def self.method` on its chain is what the call meets) */
  int mi = call_target(c, node, k, "method", cm ? CT_CMETHOD : 0, NULL);
  return mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 && !comp_scope_is_prelude(c, mi);
}

/* True if `node` is a `method(:sym)` / `<recv>.method(:sym)` call. */
int is_method_obj_call(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  /* Module#instance_method builds the same object, unbound (NULL self); the
     Method machinery (name/arity/owner/call-after-bind) rides it (#2676) */
  if (!nm || !(sp_streq(nm, "method") || sp_streq(nm, "instance_method")) || method_sym_arg(c, node) == NULL)
    return 0;
  /* a receiver whose class has a `method` of the program's own calls that
     (#10719); its super is the builtin, marked builtin_only
     (desugar_method_override_super) */
  if (is_method_ref_name(nm) && !cplan_builtin_call(c, node) && method_user_override_recv(c, node))
    return 0;
  return 1;
}

/* The target method scope index bound by a `method(:sym)` node, or -1
   (e.g. a top-level Kernel method like `puts`, or a builtin-array receiver).
   *cls and *sg (when given) are where the lookup searched: the class whose
   chain it took (-1 for main's or none) and its side (1: the class
   methods), as an alias's owner is asked (method_obj_alias_owner) and a
   Method of a copy renders the class (method_obj_from_class). */
/* The object a method node's chain was bound to: the argument of the nearest `bind` (or bind_call) on it, a
   local written once followed to its value; -1 where there is none */
static int method_bound_object(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  for (int n = node, hops = 0; n >= 0 && hops < 32; hops++) {
    if (nt_kind(nt, n) == NK_LocalVariableReadNode) {
      const char *vn = nt_str(nt, n, "name");
      const Scope *sc = comp_scope_of(c, n);
      int val = -1, writes = 0;
      for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
        const char *wn = nt_str(nt, w, "name");
        if (comp_scope_of(c, w) != sc || !wn || !vn || !sp_streq(wn, vn)) continue;
        val = nt_ref(nt, w, "value");
        writes++;
      }
      n = writes == 1 ? val : -1;
      continue;
    }
    if (nt_kind(nt, n) != NK_CallNode) break;
    const char *nm = nt_str(nt, n, "name");
    int argc = 0;
    const int *av = call_args(nt, n, &argc);
    if (nm && argc >= 1 && (sp_streq(nm, "bind") || sp_streq(nm, "bind_call"))) return av[0];
    if (!nm || (!sp_streq(nm, "call") && !sp_streq(nm, "[]") && !sp_streq(nm, "super_method") &&
                !sp_streq(nm, "unbind") && !nt_name_is(nt, n, SYM_DUP) && !nt_name_is(nt, n, SYM_CLONE)))
      break;
    n = nt_ref(nt, n, "receiver");
  }
  return -1;
}
/* Is method mi a module's own instance method whose body calls super? */
static int method_is_module_super(Compiler *c, int mi) {
  if (mi < 0) return 0;
  const Scope *m = &c->scopes[mi];
  return !m->is_cmethod && m->class_id >= 0 && m->def_node >= 0 && comp_class_is_module(c, &c->classes[m->class_id]) &&
         (nt_subtree_has_kind(c->nt, m->def_node, NK_SuperNode) || nt_subtree_has_kind(c->nt, m->def_node, NK_ForwardingSuperNode));
}
/* A module's method that calls super runs, bound to an object of a class the module is mixed into, as that
   class's copy: the module's own body has no superclass to reach */
int method_bound_copy(Compiler *c, int node, int mi) {
  if (mi < 0) return mi;
  const Scope *m = &c->scopes[mi];
  if (!method_is_module_super(c, mi)) return mi;
  int obj = method_bound_object(c, node);
  if (obj < 0) return mi;
  TyKind t = infer_type(c, obj);
  if (!ty_is_object(t)) return mi;
  /* (a module that defines the name again leaves the capture's version with no copy to tell it by) */
  for (int i = 0; i < c->nscopes; i++)
    if (i != mi && c->scopes[i].class_id == m->class_id && !c->scopes[i].is_cmethod && sp_streq(c->scopes[i].name, m->name)) return mi;
  for (int k = ty_object_class(t); k >= 0; k = c->classes[k].parent)
    for (int i = 0; i < c->nscopes; i++) {
      const Scope *s = &c->scopes[i];
      if (s->class_id == k && s->def_node == m->def_node && !s->is_cmethod && s->origin_module_ci == m->class_id + 1 &&
          sp_streq(s->name, m->name))   /* (a copy a later include keeps as a shadow is not emitted for a bound call) */
        return i;
    }
  return mi;
}
static int method_obj_lookup(Compiler *c, int node, int *cls, int *sg) {
  const NodeTable *nt = c->nt;
  int k = -1, side = 0, copy = -1;
  if (cls) *cls = -1;
  if (sg) *sg = 0;
  /* <method>.super_method: the same-named method one step up the defining
     class's ancestor chain, or -1 (nil) when there is none (#3247). */
  if (node >= 0 && nt_kind(nt, node) == NK_CallNode && nt_name_is(nt, node, SYM_SUPER_METHOD)) {
    int imn = method_recv_node(c, nt_ref(nt, node, "receiver"));
    int mi = imn >= 0 ? method_obj_lookup(c, imn, NULL, NULL) : -1;
    mi = method_bound_copy(c, nt_ref(nt, node, "receiver"), mi);
    return mi >= 0 ? cplan_super_method_target(c, mi) : -1;
  }
  const char *sym = method_sym_arg(c, node);
  if (!sym) return -1;
  int recv = nt_ref(nt, node, "receiver");
  /* Klass.instance_method(:m): the class's INSTANCE method (Klass.method(:m)
     would be the class method) */
  {
    const char *nm0 = nt_str(nt, node, "name");
    if (nm0 && sp_streq(nm0, "instance_method")) {
      /* a name desugar_builtin_method_obj retargeted at a top-level __bam_
         wrapper (a builtin instance method of the class the receiver names)
         is no method of the class: resolve it top-level as `method` does.
         A literal `:__bam_` name the program wrote is an ordinary method of
         the class, not a wrapper (bam_name_is_no_wrapper). */
      int ian = 0;
      const int *iav = call_args(nt, node, &ian);
      if (ian >= 1 && bam_wrapper_symbol(nt, iav[0]))
        return call_target(c, node, -1, sym, CT_CAPTURE | CT_TOP, NULL);
      if (cplan_missing_instance_class(c, node) >= 0) return -1;
      const char *rn = (recv >= 0 && (nt_is_const_ref_kind(nt_kind(nt, recv))))
                       ? nt_str(nt, recv, "name") : NULL;
      /* (the class the receiver names: an alias's, a class body's self) */
      k = recv >= 0 && (rn || nt_kind(nt, recv) == NK_SelfNode) ? class_recv_static_ci(c, recv) : -1;
      /* self in a class method, bare or `self.`: the class, whose copy of a
         mixin's class method runs there (not a self an instance_eval
         rebinds); bare in a class body: that class */
      if (k < 0 && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && ie_class_of(c, node) == -1 &&
          !(recv >= 0 && (nt_int(nt, recv, "ie_rself", 0) || nt_pass_flag(nt, recv, NT_PF_IE_SELF)))) {
        const Scope *ss = comp_scope_of(c, node);
        if (ss && ss->is_cmethod && ss->class_id >= 0) k = ss->class_id;
        else if (recv < 0) { int cb = self_class_body(c, node); k = cb >= 0 && cb < c->nclasses && c->classes[cb].name ? cb : -1; }
      }
      /* `@k.instance_method(:m)` on an ivar holding one class: that class's instance method, as `@k.method`
         takes its class-side one below; the maker tests the slot's class at run time (emit_method_obj_target) */
      if (k < 0 && recv >= 0 && nt_kind(nt, recv) == NK_InstanceVariableReadNode && infer_type(c, recv) == TY_CLASS)
        k = class_ivar_static_ci(c, recv);
      /* `self.class.instance_method(:m)` in an instance method of a class nothing inherits from: that class's */
      if (k < 0) k = self_class_of_instance_ci(c, recv);
      goto found;
    }
  }
  /* a bare `method(:m)` names what a bare `m` would call: inside a class
     method self is the class, so its class methods come first (Ruby's
     method lookup, comp_self_call_mi) */
  if (recv < 0) {
    int mi = comp_self_call_mi(c, node, sym);
    /* (a module main extends or Object includes, where main's chain meets it at the capture: its owner's. Not an
       Object prepend's: Object's prepends emit no body a Method can bind yet) */
    int mst = mi < 0 || c->scopes[mi].class_id < 0 ? cplan_main_chain_step(c, node, sym) : -1;
    /* (with a top-level def found, only an extend answers ahead of it) */
    if (mi >= 0 && mst != EMC_EXTEND) mst = -1;
    if (mst > EMC_CORE && mst != EMC_PREPEND) {
      int im = call_target(c, node, -1, sym, CT_INCLUDED, NULL);
      if (im >= 0) {
        k = c->scopes[im].origin_module_ci > 0 ? c->scopes[im].origin_module_ci - 1 : c->scopes[im].class_id, side = 0;
        copy = im;
        if (k >= 0) goto found;
      }
      /* (Object's own entry the program's `class Object` reopening makes: bound on Object) */
      if (mst == EMC_OWN) { k = comp_core_class(c, CORE_OBJECT), side = 0; if (k >= 0) goto found; }
    }
    /* (a guarded include's copy in Object, behind the capture's test of the include, bam_main_guarded_capture: the
       copy, the module's method) */
    if (mi < 0 && (nt_int(nt, node, "bam_guard_done", 0) || nt_int(nt, node, "main_capture_absent", 0))) {
      int oc = comp_core_class(c, CORE_OBJECT), gm = cplan_guarded_include_module(c, oc, sym);
      int cp = gm >= 0 ? call_target(c, node, oc, sym, CT_OWN, NULL) : -1;
      if (cp >= 0) {
        if (cls) *cls = c->scopes[cp].origin_module_ci > 0 ? c->scopes[cp].origin_module_ci - 1 : gm;
        return cp;
      }
    }
    if (mi < 0) return cplan_capture_missing(c, node);
    k = c->scopes[mi].class_id, side = k >= 0 && c->scopes[mi].is_cmethod;
    if (k < 0) {
      /* (a version of Object's that main's top-level ask meets is the
         capture's on Object: ML_OBJECT) */
      MethodLookup tl = { .def_class = -1 };
      int t = call_target(c, node, k, sym, CT_CAPTURE | CT_TOP, &tl);
      if (t >= 0 || tl.kind != ML_OBJECT) return t;
      k = comp_core_class(c, CORE_OBJECT);
    }
    goto found;
  }
  /* a receiver whose method() was retargeted at a synthesized __bam_* wrapper
     (desugar_builtin_method_obj) -- for an object accessor the wrapper is a
     TOP-LEVEL def, not in the object's own class chain, so resolve it there
     (a class method's self too, a class's own reader's) */
  int an = 0;
  const int *av = call_args(nt, node, &an);
  if (an >= 1 && bam_wrapper_symbol(nt, av[0]))
    return call_target(c, node, -1, sym, CT_CAPTURE | CT_TOP, NULL);
  /* `self.method(:m)` in a class method: self is the class */
  if (nt_kind(nt, recv) == NK_SelfNode) {
    Scope *ss = comp_scope_of(c, node);
    if (ss && ss->is_cmethod && ss->class_id >= 0) { k = ss->class_id, side = 1; goto found; }
  }
  TyKind rt = infer_type(c, recv);
  if (ty_is_object(rt)) {
    k = ty_object_class(rt);
    if (cplan_missing_method(c, node, k)) return -1;
    goto found;
  }
  /* (a boxed value's capture behind its instance_of? test: the class's method_missing wrapper,
     desugar_missing_method_obj) */
  if (rt == TY_POLY && nt_int(nt, node, "mm_target", 0) > 0) {
    int mw = cplan_capture_missing(c, node);
    if (mw >= 0 && cls) *cls = c->scopes[mw].class_id;
    if (mw >= 0 && sg) *sg = 0;
    return mw;
  }
  /* Klass.method(:cmeth) / Module.method(:mf): the class-side method */
  if (rt == TY_CLASS && (nt_is_const_ref_kind(nt_kind(nt, recv)))) {
    /* `Outer::Mod.method(:m)` names the class by its last segment, as every
       other constant receiver resolves */
    k = class_recv_static_ci(c, recv), side = 1;
    if (k >= 0) goto found;
  }
  /* `self.class.method(:cmeth)` in an instance method of a class nothing
     inherits from: that class's class-side method */
  if (rt == TY_CLASS) {
    k = self_class_static_ci(c, recv), side = 1;
    if (k >= 0) goto found;
  }
  /* `@k.method(:cmeth)` on an ivar holding one class: that class's
     class-side method, as a local's resolves through its constant; the
     Method's maker tests the slot's class at run time
     (emit_method_obj_target), since an unwritten slot is nil */
  if (rt == TY_CLASS && nt_kind(nt, recv) == NK_InstanceVariableReadNode) {
    k = class_ivar_static_ci(c, recv), side = 1;
    if (k >= 0 && call_target(c, node, k, sym, CT_CAPTURE | CT_CMETHOD, NULL) >= 0) goto found;
  }
  /* `nil.method(:fmt)`, `1.method(:fmt)`: a builtin value's capture of a top-level def, Object's private method
     behind the builtin's own (desugar_builtin_method_obj leaves the capture bare where nothing in front answers),
     one that reads no self, which its lowering would take as main's */
  if (rt != TY_POLY && rt != TY_CLASS && !ty_is_untyped(rt) && !cplan_top_name_reads_self(c, sym)) {
    int t = call_target(c, node, -1, sym, CT_CAPTURE | CT_TOP, NULL);
    if (t >= 0 && c->scopes[t].class_id < 0 && !c->scopes[t].is_cmethod) return t;
  }
  return -1;
found:
  if (k < 0) return -1;
  if (cls) *cls = k;
  if (sg) *sg = side;
  int mi = call_target(c, node, k, sym, CT_CAPTURE | (side ? CT_CMETHOD : 0), NULL);
  /* (the module's method where the module has no function of it, its copies in the modules that include it alone
     made, `module B; include A; end; include B`: Object's copy, which main's call runs) */
  if (mi >= 0 && copy >= 0 && comp_scope_copied_away(c, mi)) mi = copy;
  /* (a class's own method_missing entry, on its class side too: missing_cmethod_obj) */
  if (mi < 0) mi = cplan_capture_missing(c, node);
  /* (an object's capture of a top-level def, Object's private method at the chain's end, one that reads no self) */
  if (mi < 0 && !side && recv >= 0 && ty_is_object(infer_type(c, recv)) && !cplan_top_name_reads_self(c, sym)) {
    int t = call_target(c, node, -1, sym, CT_CAPTURE | CT_TOP, NULL);
    if (t >= 0 && c->scopes[t].class_id < 0 && !c->scopes[t].is_cmethod) mi = t;
  }
  return mi;
}

/* The class or module the alias a `method(:sym)` node names was made in, as
   the Method's #owner answers (cplan_alias_holder), *sg 1 for its singleton
   (an alias in a `class << self`); -1 where the name is no alias's there */
int method_obj_alias_owner(Compiler *c, int node, int *sg) {
  int k, side, mi = method_obj_lookup(c, node, &k, &side);
  *sg = 0;
  return mi >= 0 ? cplan_alias_holder(c, node, k, method_sym_arg(c, node), side, sg) : -1;
}

/* A yielding method is spliced into each call site and has no function of
   its own; a Method object calls it through its proc form, the clone whose
   `yield` is a call on the block the Method passes (make_yield_proc_forms
   makes one for every method a `method(:name)` names). */
int method_obj_target_mi(Compiler *c, int node) {
  int mi = method_obj_lookup(c, node, NULL, NULL);
  /* a lowering's own helper is no method a Method can name */
  if (comp_scope_is_private_helper(c, mi)) return -1;
  /* Looking up a block wrapper by name would keep only the final def. */
  if (mi >= 0 && c->scopes[mi].entry && nt_name_is(c->nt, node, SYM_SUPER_METHOD)) return mi;
  int pf = scope_proc_form_of(c, mi);
  return pf >= 0 ? pf : mi;
}

/* Is capture node the `super` of the program's own `method` (`def method(n) = super`), which binds the builtin's on
   self: a method of any class below, as a capture on self does? */
static int method_obj_own_super(Compiler *c, int node) {
  int recv = nt_ref(c->nt, node, "receiver");
  Scope *s = recv >= 0 && nt_kind(c->nt, recv) == NK_SelfNode ? comp_scope_of(c, node) : NULL;
  return s && !s->is_cmethod && s->class_id >= 0 && s->name && sp_streq(comp_scope_user_name(s), "method");
}
/* See analyze.h. */
int method_obj_self_family(Compiler *c, int node, int **cls_out, int **mi_out) {
  const NodeTable *nt = c->nt;
  *cls_out = NULL; *mi_out = NULL;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode || !nt_name_is(nt, node, SYM_METHOD)) return 0;
  const char *sym = method_sym_arg(c, node);
  if (!sym || (cplan_builtin_call(c, node) ? !method_obj_own_super(c, node) : method_user_override_recv(c, node))) return 0;
  /* (a public_method keeps its own path: its visibility check reads the capture's static target) */
  if (nt_pass_flag(nt, node, NT_PF_PUBLIC_CAPTURE)) return 0;
  int recv = nt_ref(nt, node, "receiver"), sk;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    Scope *ss = comp_scope_of(c, node);
    if (!ss || ss->is_cmethod || ss->class_id < 0) return 0;
    sk = ss->class_id;
  }
  else {
    /* (a local's or an ivar's read, which the switch reads again at no cost, holding an object of the program's) */
    NodeKind rk = nt_kind(nt, recv);
    if (rk != NK_LocalVariableReadNode && rk != NK_InstanceVariableReadNode) return 0;
    TyKind rt = infer_type(c, recv);
    if (!ty_is_object(rt)) return 0;
    sk = ty_object_class(rt);
    if (sk < 0) return 0;
  }
  const ClassInfo *ki = &c->classes[sk];
  /* (self an object of the program's, whose head carries its class id) */
  if (comp_class_is_module(c, ki) || ki->is_value_type || is_builtin_reopen(ki->name)) return 0;
  int base = method_obj_target_mi(c, node), n = 0, kept = 0;
  CplanClassArm *arms = cplan_capture_class_arms(c, node, sym, &n);
  int *cls = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1)), *mis = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1));
  for (int i = 0; i < n; i++) {
    int k = arms[i].cls;
    if (k == sk || !is_descendant(c, k, sk)) continue;
    const ClassInfo *di = &c->classes[k];
    if (comp_class_is_module(c, di) || di->is_value_type) continue;
    /* The capture can bind a different definition of an override on
       each run. Its entry selects the version before the Method escapes. */
    int entry = arms[i].kind == CP_CARM_ENTRY;
    if ((!entry && arms[i].kind != CP_CARM_METHOD) || arms[i].mi < 0) continue;
    int pf = entry ? -1 : scope_proc_form_of(c, arms[i].mi), ami = pf >= 0 ? pf : arms[i].mi;
    if (ami == base || comp_scope_is_private_helper(c, ami)) continue;
    /* (an override an included or prepended module copies in keeps the capture's own path: its function takes
       the includer as self, which a bind of the Method to an object of another class would not hand it) */
    if (c->scopes[arms[i].mi].origin_module_ci > 0 || c->scopes[arms[i].mi].is_include_copy ||
        c->scopes[arms[i].mi].is_prepend_copy) continue;
    cls[kept] = k; mis[kept] = ami; kept++;
  }
  free(arms);
  if (!kept) { free(cls); free(mis); return 0; }
  *cls_out = cls; *mi_out = mis;
  return kept;
}

/* See analyze.h. */
int method_obj_from_class(Compiler *c, int node) {
  int from;
  (void)method_obj_lookup(c, node, &from, NULL);
  return from;
}

/* The method name of `k.instance_method(:m)` that names no one target, or
   NULL: k is a Class value only the run time knows (a parameter, a local
   written more than one class, a poly slot), which method_obj_target_mi does
   not resolve (a local holding one class is retargeted to its constant), or
   a user class constant with no `m` at all. A bind_call on it dispatches on
   the class (class_value_bind_call_target), and a class without `m` raises
   NameError. A name every object answers (`to_s`, `inspect`, ...) is left
   alone: a class without its own is not a class without it. */
const char *class_value_instance_method_sym(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return NULL;
  const char *nm = nt_str(nt, node, "name");
  if (!nm || !sp_streq(nm, "instance_method") || method_obj_target_mi(c, node) >= 0) return NULL;
  int recv = nt_ref(nt, node, "receiver");
  const char *sym = method_sym_arg(c, node);
  if (recv < 0 || !sym || builtin_object_method_known(sym)) return NULL;
  TyKind rt = infer_type(c, recv);
  if (rt == TY_POLY || (rt == TY_CLASS && class_recv_is_dynamic(c, recv)))
    return cplan_boxed_instance_name(c, node, nm, rt, 1) ? NULL : sym;
  int ci = rt == TY_CLASS ? class_recv_static_ci(c, recv) : -1;
  return ci >= 0 && !is_builtin_reopen(c->classes[ci].name) ? sym : NULL;
}

/* The method `recv.instance_method(:sym)` (call id, its receiver boxed) captures when the receiver holds the Class
   object of k itself, or -1 where k has no such method or the receiver cannot hold k (emit_boxed_class_instance_method's
   case for k, also used by cplan_record_held_methods). A class or module the value
   only inherits from, which poly_cls_value_reaches also counts, takes no case: the switch keys on the class the value
   is. Where the receiver's class facts are bounded they say which Class objects it holds. */
int boxed_class_instance_method_target(Compiler *c, int id, int k, const char *sym, MethodLookup *ml) {
  if (k < 0 || k >= c->nclasses || !sym || !poly_cls_value_reaches(c, id, k)) return -1;
  int recv = nt_ref(c->nt, id, "receiver");
  const ClsSet *cs = recv >= 0 ? cls_fact_node(c, recv) : NULL;
  if (cs && !cs->all && k < c->cls_fact_ncls && !cls_set_has(cs, k + c->cls_fact_ncls)) return -1;
  int mi = cplan_instance_target(c, id, k, sym, ml);
  return cplan_instance_bind_call(c, id) ? cplan_bind_attr_target(c, k, sym, mi, ml) : mi;
}

/* The instance method that class `ci` binds for such a bind_call, or -1 when
   `ci` has no `sym`. A class held by value and a module (whose method binds
   any object) have no arm, nor has a target taking a block, which the arms
   do not pass: *armless is set for them. */
int class_value_bind_call_target(Compiler *c, int cap, int ci, const char *sym, int *armless) {
  if (ci < 0 || ci >= c->nclasses || is_builtin_reopen(c->classes[ci].name)) return -1;
  if (cap >= 0 && cls_fact_excludes_class_value(c, nt_ref(c->nt, cap, "receiver"), ci)) return -1;
  /* (the method `ci.instance_method(sym)` captures where cap, the call that makes the Method, runs) */
  MethodLookup mml = { .def_class = -1 };
  int mi = cplan_instance_target(c, cap, ci, sym, &mml);
  /* (an entry that tells the versions apart at run time is a method these arms have no call of, and no survey asks the
     capture's entry for them: the table's method stands for that class, as the arm has always bound it) */
  if (mml.kind == ML_ENTRY) {
    mtab_enter(c);   /* (the table's method with no site: the answer the arms below bind) */
    mi = call_target(c, -1, ci, sym, CT_METHODS | CT_SHARED, &mml);
    mtab_leave(c);
  }
  mi = cplan_bind_attr_target(c, ci, sym, mi, &mml);
  if (mi < 0) return -1;
  const ClassInfo *k = &c->classes[ci];
  Scope *tm = &c->scopes[mi];
  if (k->is_value_type || comp_class_is_module(c, k) ||
      tm->yields || (tm->blk_param && tm->blk_param[0])) {
    if (armless) *armless = 1;
    return -1;
  }
  return mi;
}

/* The class of such a node's receiver (class_value_instance_method_sym)
   where it is a class constant, else -1 */
int class_value_bind_call_static_ci(Compiler *c, int cap) {
  int recv = cap >= 0 && nt_kind(c->nt, cap) == NK_CallNode ? nt_ref(c->nt, cap, "receiver") : -1;
  if (recv < 0) return -1;
  return infer_type(c, recv) == TY_CLASS && !class_recv_is_dynamic(c, recv) ? class_recv_static_ci(c, recv) : -1;
}

/* Whether class k takes an arm of such a bind_call: the class constant's
   own class alone, any class where the Class value is the run time's
   (an arm for another class called a method no call reaches, which was
   never emitted) */
int class_value_bind_call_arm_class(Compiler *c, int cap, int k) {
  int sci = class_value_bind_call_static_ci(c, cap);
  return sci < 0 || k == sci;
}

/* Whether a bind_call on such a node (class_value_instance_method_sym) meets
   a class it has no arm for: a user class the arms skip, a builtin the
   program reopens with the method, or, for a Class value the run time
   picks, a core class's method of the name, which a builtin class held in
   it would answer. The call is refused rather than raise NameError there.
   A class constant binds its own class's alone. */
int class_value_bind_call_gap(Compiler *c, int node) {
  const char *sym = class_value_instance_method_sym(c, node);
  if (!sym) return 0;
  int recv = nt_ref(c->nt, node, "receiver");
  int sci = class_value_bind_call_static_ci(c, node);
  int armless = 0;
  for (int k = sci >= 0 ? sci : 0; k < (sci >= 0 ? sci + 1 : c->nclasses) && !armless; k++) {
    if (is_builtin_reopen(c->classes[k].name)) armless = call_target(c, node, k, sym, CT_CAPTURE, NULL) >= 0;
    else (void)class_value_bind_call_target(c, node, k, sym, &armless);
  }
  return armless || (core_method_name(sym) && class_recv_static_ci(c, recv) < 0);
}

/* The Ruby return kind of a typed-array adapter Method (`<array>.method(:op)`)
   with no target scope: IntArray `push` answers the array, `[]`/`[]=` the int
   element; StrArray `push` the array, `[]`/`[]=` the String element; anything
   else is TY_UNKNOWN (not an adapter). The analyzer's inferred type and the
   codegen's stamped SP_BM_RET_* must not drift -- both read this helper. */
TyKind method_obj_adapter_ret(TyKind arr, const char *op) {
  if (!op) return TY_UNKNOWN;
  if (arr == TY_INT_ARRAY) {
    if (sp_streq(op, "push")) return TY_INT_ARRAY;
    if (is_element_access(op)) return TY_INT;
  }
  else if (arr == TY_STR_ARRAY) {
    if (sp_streq(op, "push")) return TY_STR_ARRAY;
    if (is_element_access(op)) return TY_STRING;
  }
  return TY_UNKNOWN;
}

/* Is this Method-typed expression an UnboundMethod (instance_method with no
   bind crossed, unbind), a Method (a bound lookup, a bind), or untold
   (analyze.h)? Resolves the same way method_recv_node does, but a bind on the
   path means the value is bound (#2724). */
/* (depth: a local's write is followed through the locals it reads, and
   `m = m` or `a = b; b = a` reads one it is already following) */
static MethodKind method_expr_kind_d(Compiler *c, int recv, int depth);
typedef struct { Compiler *c; int root, depth; MethodKind kind; } MekWalk;
static int method_expr_kind_leaf(const VpLeaf *lf, void *ud) {
  MekWalk *w = ud;
  if (lf->kind == VPK_NIL) return 0;   /* absent branch is nil, of no kind */
  /* a falsy-reaching left operand of `&&` evaluates to nil/false, never a Method */
  if ((lf->reach & VPR_FALSY) || lf->kind != VPK_EXPR || lf->node == w->root) {
    w->kind = MK_UNTOLD;
    return 1;
  }
  MethodKind ak = method_expr_kind_d(w->c, lf->node, w->depth + 1);
  if (ak == MK_UNTOLD || (w->kind != MK_UNTOLD && ak != w->kind)) { w->kind = MK_UNTOLD; return 1; }
  w->kind = ak;
  return 0;
}
static MethodKind method_expr_kind_d(Compiler *c, int recv, int depth) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || depth > 8) return MK_UNTOLD;
  if (nt_kind(nt, recv) == NK_CallNode) {
    const char *nm = nt_str(nt, recv, "name");
    /* (bind_call answers what the method returns, no Method of its own) */
    if (is_bind_name(nm) || (is_bound_method_maker(nm) && method_sym_arg(c, recv) != NULL)) return MK_BOUND;
    if ((is_instance_method_name(nm) && method_sym_arg(c, recv) != NULL) || is_unbind_name(nm)) return MK_UNBOUND;
    if (is_super_method_name(nm)) return method_expr_kind_d(c, nt_ref(nt, recv, "receiver"), depth + 1);
    return MK_UNTOLD;
  }
  /* (a local: the kind of its one write's value, which every write kind counts against, local_sole_write; a
     re-written local is dynamic) */
  if (nt_kind(nt, recv) == NK_LocalVariableReadNode) {
    int v = local_sole_write(c, recv);
    return v >= 0 ? method_expr_kind_d(c, v, depth + 1) : MK_UNTOLD;
  }
  /* (an expression of branches, `c ? a.unbind : b.unbind`: the kind every
     branch's value has, untold where they differ; a branch left out is
     nil, of no kind) */
  MekWalk w = { c, recv, depth, MK_UNTOLD };
  for_each_value_position(nt, recv, VP_AND_LEFT | VPS_ALL | VP_WRITES, method_expr_kind_leaf, &w);
  return w.kind;
}
MethodKind method_expr_kind(Compiler *c, int recv) { return method_expr_kind_d(c, recv, 0); }

/* A captured definition bypasses ordinary inheritance. Passing another
   class as self works for a body that uses it as a value. A lookup on
   self, super or a class instance variable needs a body specialized for
   that receiver, which might have overridden this very method. */
static NtWalkAction singleton_bind_lookup(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_ivar_kind(k) || nt_is_super_kind(k)) return NT_WALK_STOP;
  if (k == NK_CallNode) {
    int r = nt_ref(nt, id, "receiver");
    const char *name = nt_str(nt, id, "name");
    /* A nested Method can capture the class through a parameter or
       local too. Its lookup is not covered by the outer proof. */
    if (!name || is_bound_method_maker(name)) return NT_WALK_STOP;
    if ((r < 0 || nt_kind(nt, r) == NK_SelfNode) &&
        (!sp_streq(name, "block_given?") || comp_name_answered(ud, name, 1))) return NT_WALK_STOP;
  }
  return NT_WALK_CONTINUE;
}

int an_singleton_bind_shared(Compiler *c, const Scope *s) {
  if (nt_walk_preorder(c->nt, s->body, singleton_bind_lookup, c)) return 0;
  for (int i = 0; s->pdefault && i < s->nparams; i++)
    if (nt_walk_preorder(c->nt, s->pdefault[i], singleton_bind_lookup, c)) return 0;
  return 1;
}

/* Do two `method(:sym)` nodes bind the same method the same way: the one
   target, both with or both without a receiver, and a constant receiver
   (the class a class method runs on) the same constant? */
static int method_nodes_same_target(Compiler *c, int a, int b) {
  const NodeTable *nt = c->nt;
  const char *na = nt_str(nt, a, "name"), *nb = nt_str(nt, b, "name");
  if (!na || !nb || !sp_streq(na, nb)) return 0;
  int ra = nt_ref(nt, a, "receiver"), rb = nt_ref(nt, b, "receiver");
  if ((ra < 0) != (rb < 0)) return 0;
  int ca = ra >= 0 && (nt_is_const_ref_kind(nt_kind(nt, ra)));
  int cb = rb >= 0 && (nt_is_const_ref_kind(nt_kind(nt, rb)));
  if (ca != cb) return 0;
  if (ca) {
    const char *sa = nt_str(nt, ra, "name"), *sb = nt_str(nt, rb, "name");
    if (!sa || !sb || !sp_streq(sa, sb)) return 0;
  }
  int ta = method_obj_target_mi(c, a);
  if (ta < 0 || ta != method_obj_target_mi(c, b)) return 0;
  /* Distinct parent lookups can straddle a removal even when the
     static table answers the same function. A version entry already
     accounts for all its possible functions. */
  const Scope *s = &c->scopes[ta];
  if (is_super_method_name(na) && s->is_cmethod && !s->entry)
    return cplan_singleton_capture_fixed(c, a, ta) && cplan_singleton_capture_fixed(c, b, ta);
  return 1;
}

/* Does the local `vn` of scope `sc` take a value that no plain write of it
   states: a parameter's argument, the target of a multiple assignment, a
   `for`, a `rescue =>` or a pattern, or an operator write (`m &&= other`)?
   What it holds then no write names. The scope's own writes of the name
   are read from their index (comp_lvw_first_sc): a walk of the program's
   targets for each Method local grew with the two multiplied. */

/* Is parameter `vn` of scope `sc` written before anything reads it: by a
   plain write that is a statement of the body itself, with no read of the
   name in a default, in a statement before it or in its own value
   (`def probe(m); m = obj.method(:f); ...`)? Its argument then reaches no
   read, and the writes say what the local holds. */
static int param_written_before_read(Compiler *c, Scope *sc, const char *vn) {
  const NodeTable *nt = c->nt;
  int body = sc->def_node >= 0 ? nt_ref(nt, sc->def_node, "body") : -1, n = 0;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode ||
      subtree_reads_local(nt, nt_ref(nt, sc->def_node, "parameters"), vn)) return 0;
  const int *st = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) {
    const char *wn = nt_kind(nt, st[i]) == NK_LocalVariableWriteNode ? nt_str(nt, st[i], "name") : NULL;
    if (wn && sp_streq(wn, vn)) return !subtree_reads_local(nt, nt_ref(nt, st[i], "value"), vn);
    if (subtree_reads_local(nt, st[i], vn)) return 0;
  }
  return 0;
}

int local_takes_unwritten_value(Compiler *c, Scope *sc, const char *vn) {
  const NodeTable *nt = c->nt;
  if (!sc || !vn) return 0;
  for (int i = 0; i < sc->nparams; i++)
    if (sc->pnames[i] && sp_streq(sc->pnames[i], vn) && !param_written_before_read(c, sc, vn)) return 1;
  int si = (int)(sc - c->scopes);
  for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode && wn && sp_streq(wn, vn) && comp_scope_of(c, w) == sc) return 1;
  }
  return !c->lvws.built;   /* (no index: nothing says the local has no such write) */
}

/* The `method(:sym)` node a Method-typed expression resolves to: either the
   call itself (inline) or, for a local variable, its assignment in scope. */
int method_recv_node(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return -1;
  if (is_method_obj_call(c, recv)) return recv;
  /* UnboundMethod#bind(obj) re-binds the same target: see through it (#2676).
     dup/clone of a method are identity copies: see through them too (#3247). */
  if (nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "name") &&
      (sp_streq(nt_str(nt, recv, "name"), "bind") ||
       nt_name_is(nt, recv, SYM_DUP) ||
       nt_name_is(nt, recv, SYM_CLONE) ||
       /* #unbind names the same target with the receiver dropped, so the
          UnboundMethod it answers resolves like the Method it came from
          (#3658) */
       sp_streq(nt_str(nt, recv, "name"), "unbind")))
    return method_recv_node(c, nt_ref(nt, recv, "receiver"));
  /* a super_method call IS a method node: method_obj_target_mi resolves it
     through the parent chain, so hand it back as-is (#3247) */
  if (nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_SUPER_METHOD) &&
      method_recv_node(c, nt_ref(nt, recv, "receiver")) >= 0)
    return recv;
  NodeKind rk = nt_kind(nt, recv);
  /* (parentheses, `(nil; o.method(:m))`, answer their last statement) */
  if (rk == NK_ParenthesesNode || rk == NK_StatementsNode) {
    int body = rk == NK_ParenthesesNode ? nt_ref(nt, recv, "body") : recv, n = 0;
    if (body >= 0 && nt_kind(nt, body) != NK_StatementsNode) return method_recv_node(c, body);
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    return n > 0 ? method_recv_node(c, st[n - 1]) : -1;
  }
  static int depth;
  static const char *active_vn[32];
  static Scope *active_sc[32];
  static const char *active_ckey[32];
  /* (a name written twice from the one before it doubles the work at each step of such a chain: past a bound the
     lookup answers that it does not know) */
  static int steps;
  if (!depth) steps = 0;
  if (++steps > 4096) return -1;
  /* A constant holding an UnboundMethod or Method: the same rules as a
     local, over every write of the constant entity (const_key_at). A
     conditional or computed write, or writes that name different methods,
     decline so the run's Method value dispatches. */
  if ((rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) && depth < 32) {
    const char *key = const_key_at(c, recv);
    if (!key) return -1;
    for (int d = 0; d < depth; d++)
      if (active_ckey[d] && sp_streq(active_ckey[d], key)) return -2;
    int found = -1, seen = 0;
    for (int w = const_writes_head(c, key); w >= 0; w = const_writes_next(c, w)) {
      if (nt_kind(nt, w) != NK_ConstantWriteNode) return -1;
      int val = nt_ref(nt, w, "value");
      active_ckey[depth] = key;
      depth++;
      int inner = val >= 0 ? method_recv_node(c, val) : -1;
      depth--;
      active_ckey[depth] = NULL;
      if (inner < 0) return -1;
      if (found < 0) found = inner;
      else if (inner != found && !method_nodes_same_target(c, found, inner)) return -1;
      seen = 1;
    }
    static const NodeKind pw[4] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                    NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
    for (int pi = 0; pi < 4; pi++)
      NT_FOREACH_KIND(nt, pw[pi], w) {
        int t = nt_ref(nt, w, "target");
        const char *wk = const_key_at(c, w), *tk = t >= 0 ? const_key_at(c, t) : NULL;
        if ((!wk || !sp_streq(wk, key)) && (!tk || !sp_streq(tk, key))) continue;
        if (pw[pi] != NK_ConstantPathWriteNode) return -1;
        int val = nt_ref(nt, w, "value");
        active_ckey[depth] = key;
        depth++;
        int inner = val >= 0 ? method_recv_node(c, val) : -1;
        depth--;
        active_ckey[depth] = NULL;
        if (inner < 0) return -1;
        if (found < 0) found = inner;
        else if (inner != found && !method_nodes_same_target(c, found, inner)) return -1;
        seen = 1;
      }
    return seen ? found : -1;
  }
  /* A local a define_method block reads from around it is a global of the compiler's (dmc_walk, `was_local`): the
     same rules, over every write of it. */
  if (rk == NK_GlobalVariableReadNode && nt_int(nt, recv, "was_local", 0) && depth < 32) {
    const char *gn = nt_str(nt, recv, "name");
    static const NodeKind other[4] = { NK_GlobalVariableOrWriteNode, NK_GlobalVariableAndWriteNode,
                                       NK_GlobalVariableOperatorWriteNode, NK_GlobalVariableTargetNode };
    for (int d = 0; d < depth; d++)
      if (active_ckey[d] && gn && sp_streq(active_ckey[d], gn)) return -2;
    for (int k = 0; k < 4; k++)
      NT_FOREACH_KIND(nt, other[k], w)
        if (nt_str(nt, w, "name") && gn && sp_streq(nt_str(nt, w, "name"), gn)) return -1;
    int found = -1;
    NT_FOREACH_KIND(nt, NK_GlobalVariableWriteNode, w) {
      if (!gn || !nt_str(nt, w, "name") || !sp_streq(nt_str(nt, w, "name"), gn)) continue;
      active_ckey[depth] = gn;
      depth++;
      int inner = method_recv_node(c, nt_ref(nt, w, "value"));
      depth--;
      active_ckey[depth] = NULL;
      if (inner == -2) continue;
      if (inner < 0) return -1;
      /* (bound to an object, a module's method that calls super runs as the copy of the object's class, which the
         Method knows and this lookup does not: only the unbound one, as `instance_method` gives it, is known) */
      if (inner != nt_paren_single(nt, nt_ref(nt, w, "value")) && method_is_module_super(c, method_obj_target_mi(c, inner))) return -1;
      if (found < 0) found = inner;
      else if (inner != found && !method_nodes_same_target(c, found, inner)) return -1;
    }
    return found;
  }
  if (rk == NK_LocalVariableReadNode && depth < 32) {
    const char *vn = nt_str(nt, recv, "name");
    Scope *sc = comp_scope_of(c, recv);
    /* a write reading the local it writes (`m = m.dup`) says nothing new */
    for (int d = 0; d < depth; d++)
      if (active_sc[d] == sc && vn && active_vn[d] && sp_streq(active_vn[d], vn)) return -2;
    /* Every write must name the same method: the static binding (self-ful
       or self-less, the target's signature) is the one node's, and a local
       re-written to another Method (`m = A.new.method(:x); m = method(:top)`)
       or to a value of no such node took the first write's, calling the
       second through the first's ABI (a garbage argument, or a crash).
       Such a local answers -1, and its call dispatches on the Method value
       at run time. A write of the same target again (a loop's
       `m = o.method(:x)`, `m = m.dup`) keeps the node. */
    int found = -1;
    for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
      if (comp_scope_of(c, w) != sc) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !vn || !sp_streq(wn, vn)) continue;
      int val = nt_ref(nt, w, "value");
      /* resolve the written expression with the same rules as a direct
         receiver (sees through bind/dup/clone chains, super_method) */
      active_vn[depth] = vn; active_sc[depth] = sc;
      depth++;
      int inner = method_recv_node(c, val);
      depth--;
      active_vn[depth] = NULL; active_sc[depth] = NULL;
      if (inner == -2) continue;
      if (inner < 0) return -1;
      if (found < 0) found = inner;
      else if (inner != found && !method_nodes_same_target(c, found, inner)) return -1;
    }
    /* ... and no other value may reach the local: `spare, m = 0, other`,
       `m &&= other` or a parameter's argument put another Method behind
       the one node's signature, whose call handed a boxed argument to an
       Integer parameter unchecked and unconverted */
    if (found >= 0 && local_takes_unwritten_value(c, sc, vn)) return -1;
    return found;
  }
  return -1;
}

/* Append mn to the growing list method_recv_nodes answers. */
static void mrn_push(int **out, int *n, int *cap, int mn) {
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 4;
    *out = sp_xrealloc(*out, sizeof(int) * (size_t)*cap);
  }
  (*out)[(*n)++] = mn;
}

/* A conversion can itself read a local with multiple Method writes.
   Append to one result across both levels. Return whether every value
   could be named, so an unknown source still gets dynamic evidence. */
static int append_method_nodes(Compiler *c, int recv, int **out, int *n, int *cap) {
  const NodeTable *nt = c->nt;
  int one = method_recv_node(c, recv);
  if (one >= 0) { mrn_push(out, n, cap, one); return 1; }
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, recv, "name");
  Scope *sc = comp_scope_of(c, recv);
  int start = *n, known = 1;
  for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
    if (comp_scope_of(c, w) != sc) continue;
    int mn = method_recv_node(c, nt_ref(nt, w, "value"));
    if (mn >= 0) mrn_push(out, n, cap, mn);
    else known = 0;
  }
  return known && *n > start && !local_takes_unwritten_value(c, sc, vn);
}

/* The `x.method(:m)` (or public_method) lookup whose receiver a Method expression recv holds as its own receiver:
   past each super_method, which keeps it; -1 where it comes from another (an unbind, a bind) or none is known. */
int method_receiver_lookup(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int mn = method_recv_node(c, recv);
  while (mn >= 0 && is_super_method_name(nt_str(nt, mn, "name"))) mn = method_recv_node(c, nt_ref(nt, mn, "receiver"));
  if (mn < 0) return -1;
  const char *nm = nt_str(nt, mn, "name");
  return nm && (sp_streq(nm, "method") || sp_streq(nm, "public_method")) ? mn : -1;
}
/* Every `method(:sym)` node a Method-typed local may hold: one per write
   that names one, where method_recv_node declines a local written to more
   than one method. Each target is called with the call's arguments, so the
   analysis binds them to all of them. Answers the count, the nodes in a
   malloc'd *out the caller frees (NULL for none). The list holds every
   target, however many writes there are: cut at a fixed eight, a ninth was
   bound nothing (its parameter typed Integer by default or by a direct
   call, so the String a call passed it raised TypeError), and a bound
   builtin's wrapper there was counted no call, so the call raised
   NoMethodError. */
int method_recv_nodes(Compiler *c, int recv, int **out) {
  int n = 0, cap = 0;
  *out = NULL;
  append_method_nodes(c, recv, out, &n, &cap);
  return n;
}

static int unbound_capture_name(const char *name) {
  return is_instance_method_name(name) || is_unbind_name(name) || is_super_method_name(name);
}

/* Parameter inference and held dispatch need the same capture sites.
   unbind keeps the function of the Method it was called on. super_method
   selects a new function, so retain that call as the lookup site. An unbind
   of a Method no node names (read out of a container, a parameter, a call's
   result) can hold any the program captures. */
int an_unbound_method_captures(Compiler *c, int **out) {
  if (an_calls_named_first(c, "unbind") < 0 && an_calls_named_first(c, "super_method") < 0)
    return an_calls_named_if(c, is_instance_method_name, c->nt->count, out);
  int *ids, count = an_calls_named_if(c, unbound_capture_name, c->nt->count, &ids);
  int n = 0, cap = 0, erased = 0;
  *out = NULL;
  for (int i = 0; i < count; i++) {
    int id = ids[i], recv = nt_ref(c->nt, id, "receiver");
    const char *name = nt_str(c->nt, id, "name");
    if (is_unbind_name(name)) {
      if (recv >= 0 && !append_method_nodes(c, recv, out, &n, &cap)) {
        TyKind t = infer_type(c, recv);
        erased |= t == TY_METHOD || t == TY_POLY;
      }
    }
    else if (!is_super_method_name(name) || method_expr_kind(c, recv) == MK_UNBOUND)
      mrn_push(out, &n, &cap, id);
  }
  free(ids);
  static const char *const makers[] = { "method", "public_method" };
  for (int q = 0; erased && q < 2; q++)
    for (int id = an_calls_named_first(c, makers[q]); id >= 0; id = an_calls_named_next(id))
      if (is_method_obj_call(c, id)) mrn_push(out, &n, &cap, id);
  return n;
}

/* Additional targets of one unbound capture. A super_method on self
   selects the parent of the actual override. If a container has erased
   the source of a super_method, a captured implementation can also
   escape as its parent. Inference and held dispatch share this set. */
int an_unbound_alternatives(Compiler *c, int site, int **out) {
  const NodeTable *nt = c->nt;
  int parent = is_super_method_name(nt_str(nt, site, "name"));
  int base = parent ? method_recv_node(c, nt_ref(nt, site, "receiver")) : site;
  int *cls, *mis, n = method_obj_self_family(c, base, &cls, &mis);
  free(cls);
  int cap = 0, kept = 0;
  *out = NULL;
  for (int i = 0; i < n; i++) {
    int mi = parent ? cplan_super_method_target(c, mis[i]) : mis[i];
    if (mi < 0) continue;
    /* A versioned override stores its selected function. Inference and
       bind_call must see that same set of functions after unbind. */
    if (c->scopes[mi].entry) {
      int to[2 * (VER_MAX_ARMS + 1)], count = cplan_method_held(c, mi, site, to);
      for (int j = 0; j < count; j++) mrn_push(out, &kept, &cap, to[j]);
    }
    else mrn_push(out, &kept, &cap, mi);
  }
  free(mis);
  for (int id = an_calls_named_first(c, "super_method"); id >= 0; id = an_calls_named_next(id)) {
    if (method_expr_kind(c, nt_ref(nt, id, "receiver")) != MK_UNTOLD) continue;
    int mi = method_obj_target_mi(c, site);
    if (mi >= 0 && c->scopes[mi].class_id >= 0) {
      int *parents;
      int np = cplan_capture_parents(c, mi, &parents);
      for (int i = 0; i < np; i++) mrn_push(out, &kept, &cap, parents[i]);
      free(parents);
      if (!np) {
        int sup = cplan_super_method_target(c, mi);
        if (sup >= 0) mrn_push(out, &kept, &cap, sup);
      }
    }
    break;
  }
  /* (one that yields, or takes a block, by the proc form its Method holds) */
  for (int i = 0; i < kept; i++) {
    int pf = scope_proc_form_of(c, (*out)[i]);
    if (pf >= 0) (*out)[i] = pf;
  }
  return kept;
}

/* The #owner a bound builtin's or accessor's wrapper, method mi, stands
   for (desugar_builtin_method_obj records it on the def): the class
   declaring the accessor, or -1 and the builtin's class or module by name
   in *name (NULL where no fact names one). A true's or false's own method
   is TrueClass's or FalseClass's only where the Method stands for the
   builtin: where the record cannot tell whether it reaches a program's def
   of the name instead (cplan_bam_reopen_target), a conditional prepend's,
   no fact names it */
int bam_owner(Compiler *c, int mi, const char **name) {
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  *name = dn >= 0 ? nt_str(c->nt, dn, "bam_owner") : NULL;
  if (*name && is_boolean_class_name(*name) && cplan_bam_reopen_target(c, mi) == -2) *name = NULL;
  return dn >= 0 ? (int)nt_int(c->nt, dn, "bam_owner_ci", 0) - 1 : -1;
}

/* Does wrapper mi stand for one of main's own singleton methods: was its
   bind site a capture the plan answered on main's singleton
   (cplan_main_singleton_call, recorded on the def as bam_main_sg)? Its
   owner is main's singleton class, which is not modeled. */
int bam_main_singleton(Compiler *c, int mi) {
  int dn = mi >= 0 && mi < c->nscopes ? c->scopes[mi].def_node : -1;
  return dn >= 0 && nt_int(c->nt, dn, "bam_main_sg", 0) != 0;
}

/* Is method mi a Struct member's accessor wrapper: an accessor's wrapper
   (bam_accessor) that no attr_* call declares (bam_src), named for one of
   the members of the class it stands for? An attr_* accessor in a
   Struct's class, over a member's name too, is a plain one. */
int bam_struct_member(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  const char *sym = dn >= 0 ? nt_str(nt, dn, "bam_sym") : NULL, *own;
  if (!sym || !nt_pass_flag(nt, dn, NT_PF_BAM_ACCESSOR) || nt_int(nt, dn, "bam_src", -1) >= 0) return 0;
  int ci = bam_owner(c, mi, &own);
  if (ci < 0 || !c->classes[ci].is_struct) return 0;
  const char *base = setter_base(sym);
  return comp_member_index(&c->classes[ci], ivar_name_of(base ? base : sym)) >= 0;
}

/* The kind of builtin's Method wrapper scope mi is (desugar_builtin_method_obj
   stamps it on the def): a receiver-bound one over a typed receiver, over a
   boxed one, or a Kernel function's. A scope that no maker made is none,
   whatever it or its parameters are named. */
static int bam_wrapper_kind(const Compiler *c, int mi) {
  int dn = mi >= 0 && mi < c->nscopes ? c->scopes[mi].def_node : -1;
  return dn >= 0 ? (int)nt_int(c->nt, dn, "bam_kind", BAM_KIND_NONE) : BAM_KIND_NONE;
}
int bam_is_wrapper(const Compiler *c, int mi) { return bam_wrapper_kind(c, mi) != BAM_KIND_NONE; }
int bam_recv_wrapper(const Compiler *c, int mi) { return bam_wrapper_kind(c, mi) == BAM_KIND_RECV; }
int bam_poly_wrapper(const Compiler *c, int mi) { return bam_wrapper_kind(c, mi) == BAM_KIND_POLY; }
int bam_kernel_wrapper(const Compiler *c, int mi) { return bam_wrapper_kind(c, mi) == BAM_KIND_KERNEL; }

/* Does the Symbol literal node name a Method's wrapper: one the maker
   retargeted (it stamps the builtin's own name, bam_sym, where it sets the
   wrapper's in `value`)? A String literal the maker stamps still spells the
   builtin's name in `content`, which every reader of it reads, so it names
   no wrapper; nor does a program's literal `:__bam_x`. */
int bam_wrapper_symbol(const NodeTable *nt, int node) {
  return node >= 0 && nt_kind(nt, node) == NK_SymbolNode && nt_str(nt, node, "bam_sym") != NULL;
}

/* A wrapper with a real operand parameter after its first (`__bam_r <op>
   __bam_a`, or the receiver's method taking a fixed count): not the one
   whose call sites disagree, which names its rest `*__bam_a` and takes any
   count, zero included (`s.method(:split).call`). */
int bam_binop_wrapper(const Compiler *c, int mi) {
  return bam_is_wrapper(c, mi) && c->scopes[mi].rest_idx < 0 && c->scopes[mi].nparams >= 2;
}

/* The method a local's write w makes a Method of: its target, or -1 */
static int method_write_target(Compiler *c, int w) {
  int mn = method_recv_node(c, nt_ref(c->nt, w, "value"));
  return mn >= 0 ? method_obj_target_mi(c, mn) : -1;
}

/* Does the bind site of a Method of method mi (-1: no target known) stamp the position method_recv_stamped asks for? */
static int method_target_stamped(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  return dn >= 0 && (bam_poly_wrapper(c, mi) || !nt_str(nt, dn, "bam_sym") || nt_pass_flag(nt, dn, NT_PF_BAM_ACCESSOR) ||
                     cplan_missing_guard(c, mi) >= 0);
}
/* Does the program leave Method's own source_location alone: does it name neither Method nor UnboundMethod, spell the
   name in no Symbol or String, and define it in classes alone? */
static int method_source_location_own(Compiler *c) {
  const NodeTable *nt = c->nt;
  static const NodeKind consts[] = { NK_ConstantReadNode, NK_ConstantPathNode, NK_SymbolNode, NK_StringNode };
  for (int k = 0; k < 4; k++)
    NT_FOREACH_KIND(nt, consts[k], id) {
      const char *v = nt_str(nt, id, k < 2 ? "name" : k == 2 ? "value" : "content");
      if (v && !nt_int(nt, id, "node_bi", 0) && (sp_streq(v, "Method") || sp_streq(v, "UnboundMethod") || (k > 1 && sp_streq(v, "source_location")))) return 0;
    }
  for (int s = an_scopes_named_first(c, "source_location"); s >= 0; s = an_scopes_named_next(c, "source_location", s))
    if (c->scopes[s].class_id < 0 || comp_class_is_module(c, &c->classes[c->scopes[s].class_id])) return 0;
  return 1;
}
/* Does every call of the program that makes a Method stamp the position source_location reads? A method defined from a
   Proc the program holds stands at the Proc's position, one of an eval's text at the eval's, and a delegator at
   forwardable.rb's, which the site does not stamp. */
static int method_makers_stamped(Compiler *c) {
  if (c->def_pos_apart || !method_source_location_own(c)) return 0;
  static const char *const makers[] = { "method", "public_method", "singleton_method", "instance_method",
                                        "public_instance_method", "super_method" };
  for (size_t i = 0; i < sizeof makers / sizeof makers[0]; i++)
    for (int id = an_calls_named_first(c, makers[i]); id >= 0; id = an_calls_named_next(id)) {
      int mi = method_obj_target_mi(c, id);
      if (!method_target_stamped(c, mi) || nt_int(c->nt, c->scopes[mi].def_node, "fw_from", -1) >= 0) return 0;
    }
  return 1;
}

/* Does recv, a local written more than one Method, hold only Methods whose
   bind site stamped the position a read answers from (emit_method_desc_args)?
   Each of its writes must make one, by a `method(:sym)` node with a
   target: one with none raises NameError at the bind, where CRuby may
   find the method (a module function's instance copy, a name
   respond_to_missing? answers). A parameter, which no write names, or a
   local written from one may hold the Method of each maker of the program.
   A boxed receiver stamps its selected target at capture
   (emit_capture_source). Of a fixed builtin's
   wrapper (bam_sym) only an accessor's (bam_accessor) and a method_missing
   Method's (cplan_missing_guard: none) have a known position: whether
   CRuby writes a builtin in C or in Ruby no fact tells. */
int method_recv_stamped(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, recv, "name");
  Scope *sc = comp_scope_of(c, recv);
  int n = 0;
  for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
    const char *wn = nt_str(nt, w, "name");
    if (comp_scope_of(c, w) != sc || !wn || !vn || !sp_streq(wn, vn)) continue;
    if (!method_target_stamped(c, method_write_target(c, w))) return method_makers_stamped(c);
    n++;
  }
  return n > 0 || method_makers_stamped(c);
}

/* Is method mi a builtin's wrapper whose bind site stamps no owner: one
   (bam_sym) for which no fact names the class or module that defines the
   builtin (bam_owner)? */
static int bam_owner_unknown(Compiler *c, int mi) {
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  const char *bn;
  /* (a boxed receiver's wrapper stamps the owner of the class the receiver has at run time:
     emit_poly_owner_by_recv) */
  return dn >= 0 && nt_str(c->nt, dn, "bam_sym") && bam_owner(c, mi, &bn) < 0 && !bn && !bam_poly_wrapper(c, mi);
}

/* Is the Method wrapper mi makes read by the call it is the receiver of and
   nothing else (`object.method(:to_hash).arity`, hashie's)? That call keeps
   no Method an owner read elsewhere could reach. */
static int bam_site_consumed(Compiler *c, int mi) {
  static const char *const reads[] = { "arity", "call", "name", "parameters", "source_location",
    "receiver", "owner", "inspect", "to_s", "to_proc", NULL };
  int dn = c->scopes[mi].def_node;
  int site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) - 1 : -1;
  int up = site >= 0 ? comp_recv_parent(c, site) : -1;
  const char *nm = up >= 0 ? nt_str(c->nt, up, "name") : NULL;
  for (int i = 0; nm && reads[i]; i++) if (sp_streq(nm, reads[i])) return 1;
  return 0;
}

/* Does the program make a Method of such a wrapper anywhere it can be held? */
static int program_has_bam_owner_unknown(Compiler *c) {
  for (int i = 0; i < c->nscopes; i++) if (bam_owner_unknown(c, i) && !bam_site_consumed(c, i)) return 1;
  return 0;
}

/* May recv, a Method expression no one node names, hold a builtin's Method
   whose bind site stamps no owner (bam_owner_unknown)? A local answers by
   its writes, each a `method(:sym)` node of its own; any other expression,
   a container's element, a parameter, or a local written something else,
   may hold any Method the program makes. */
int method_recv_owner_unknown(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return program_has_bam_owner_unknown(c);
  const char *vn = nt_str(nt, recv, "name");
  Scope *sc = comp_scope_of(c, recv);
  int n = 0;
  for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
    const char *wn = nt_str(nt, w, "name");
    if (comp_scope_of(c, w) != sc || !wn || !vn || !sp_streq(wn, vn)) continue;
    int mn = method_recv_node(c, nt_ref(nt, w, "value"));
    if (mn < 0) return program_has_bam_owner_unknown(c);
    if (bam_owner_unknown(c, method_obj_target_mi(c, mn))) return 1;
    n++;
  }
  return n ? 0 : program_has_bam_owner_unknown(c);
}

static int append_converted_method(Compiler *c, int v, int **out, int *n, int *cap) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return 0;
  if (!sp_streq(nt_str(nt, v, "name"), "to_proc")) {
    /* A direct factory with a single return value can supply a conversion
       too. Only inspect that value, never chase a chain of calls. */
    if (!an_program_builds_methods(c) || is_proc_literal(c, v)) return 0;
    CallPlan plan = cplan_user(c, v);
    if (plan.dispatch != CP_DIRECT || plan.mi < 0 || method_value_leaves(c, plan.mi, &v, 1) != 1 ||
        v < 0 || nt_kind(nt, v) != NK_CallNode || !sp_streq(nt_str(nt, v, "name"), "to_proc")) return 0;
  }
  return append_method_nodes(c, nt_ref(nt, v, "receiver"), out, n, cap);
}

/* A Proc local may be assigned several different Method#to_proc values.
   Its arguments must reach all those methods. The caller frees *out. */
static int converted_method_nodes(Compiler *c, int recv, int **out, int *known) {
  const NodeTable *nt = c->nt;
  int n = 0, cap = 0;
  *out = NULL;
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) {
    *known = append_converted_method(c, recv, out, &n, &cap);
    return n;
  }
  const char *vn = nt_str(nt, recv, "name");
  Scope *sc = comp_scope_of(c, recv);
  *known = 1;
  for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
    if (comp_scope_of(c, w) != sc) continue;
    *known &= append_converted_method(c, nt_ref(nt, w, "value"), out, &n, &cap);
  }
  if (!n || local_takes_unwritten_value(c, sc, vn)) *known = 0;
  return n;
}

int proc_to_proc_method_nodes(Compiler *c, int recv, int **out) {
  int known;
  return converted_method_nodes(c, recv, out, &known);
}

int proc_method_targets_known(Compiler *c, int recv) {
  int *nodes, known;
  converted_method_nodes(c, recv, &nodes, &known);
  free(nodes);
  return known;
}

/* Param-index shift for a call through a Method object. A bound
   `<recv>.method(:__bam_N)` resolves to a synthesized top-level wrapper whose
   first param (__bam_r) is carried by the Method's self slot, so positional
   call args map to params[1..]. A real instance/class method keeps self
   implicit (params are the declared ones) and shifts by 0. A target without
   a first parameter has no receiver slot to shift past. */
int method_call_param_shift(Compiler *c, int mn, int mi) {
  if (mn < 0 || mi < 0) return 0;
  if (nt_ref(c->nt, mn, "receiver") < 0) return 0;
  Scope *m = &c->scopes[mi];
  /* (a top-level def of the program's a builtin value captures, `1.method(:fmt)` (method_obj_lookup), takes no
     receiver: the compiler's wrappers are named `__`) */
  if (m->name && strncmp(m->name, "__", 2) != 0 && !comp_scope_is_private_helper(c, mi)) return 0;
  return (m->class_id < 0 && !m->is_cmethod && m->nparams > 0 && m->pnames) ? 1 : 0;
}

/* True when scope `scope_idx` contains an explicit `return`, which needs
   a return funnel when the method is inlined at its call sites. */
int scope_has_return(Compiler *c, int scope_idx) {
  return comp_ret_first(c, scope_idx) >= 0;
}

/* Resolve a block-bearing CallNode to an INLINE-ABLE yielding user method:
   mirrors emit_inline_call_x's resolution (free function -> implicit-self
   chain -> Cls class method -> object-receiver chain) and its
   yields guard. -1 for anything else -- builtin iterators, `loop`,
   `catch`, proc/lambda literals, and methods the inliner would refuse. */
int call_user_yield_mi(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name) return -1;
  int mi = -1;
  if (recv < 0) mi = comp_self_call_mi(c, id, name);
  else {
    TyKind rt = infer_type(c, recv);
    NodeKind rk = nt_kind(nt, recv);
    /* a scoped receiver (NS::Base.transaction { }) resolves by its leaf name,
       the key classes are indexed under */
    const char *cname = ((nt_is_const_ref_kind(rk)))
                        ? key_name(c, recv) : NULL;
    /* ... and `self.class.run { }` by the class self.class names, as the
       inliner does (self_class_static_ci) */
    int ci = cname ? const_node_class_index(c, recv) : self_class_static_ci(c, recv);
    if (ci >= 0) mi = call_target(c, id, ci, name, CT_CMETHOD, NULL);
    else if (ty_is_object(rt)) mi = call_target(c, id, ty_object_class(rt), name, 0, NULL);
  }
  if (mi < 0) return -1;
  Scope *m = &c->scopes[mi];
  if (!m->yields) return -1;
  return mi;
}

/* The RangeNode behind a TY_RANGE local-variable read, when the local has
   exactly one write anywhere in the program (a plain LocalVariableWriteNode
   in the read's own scope) and that write's value is a (possibly
   parenthesized) range literal. Lets endpoint-shape checks (endless /
   Float::INFINITY size, take/first prefix) see through the local, e.g.
   `r = (1..Float::INFINITY); r.size`. Same-name writes elsewhere -- other
   scopes, destructures, or/and/op-assigns -- disqualify conservatively
   (there is no depth field to tell a captured outer write apart), and so
   does a parameter or block-local of that name in the read's scope (a
   block's or a lambda's among them) or in a def that scope closes over
   (Scope.env_host: a define_method block reads its def's locals): it
   binds the local too, to a value the literal does not describe (`def
   f(r) r.each { }; r = (1...3)` walks the caller's Range). Another
   method's parameter binds a local of its own.
   Returns -1 when the receiver has any other origin. `pure`: callers re-emit
   the endpoints at the use site, so both must be literals or constant reads;
   a caller that reads only the literal's shape (whether it has an end)
   takes any. `scoped`: a write in a scope that cannot reach the read's local
   (another def's, a required library's) is another local, and is passed
   over; only one in the read's own scope, or in a define_method block whose
   environment leads back to it (env_host), counts. */
static int local_sole_range_node_x(Compiler *c, int recv, int pure, int scoped) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return -1;
  NodeKind rk = nt_kind(nt, recv);
  if (rk != NK_LocalVariableReadNode) return -1;
  const char *vn = nt_str(nt, recv, "name");
  if (!vn) return -1;
  /* (not the node scan below first: most names are never given a Range literal) */
  int ranged = 0;
  for (int w = comp_lvw_first(c, vn); w >= 0 && !ranged; w = comp_lvw_next(c, w))
    ranged = nt_kind(nt, w) == NK_LocalVariableWriteNode && sp_streq(nt_str(nt, w, "name"), vn) &&
             nt_kind(nt, nt_paren_single(nt, nt_ref(nt, w, "value"))) == NK_RangeNode;
  if (!ranged) return -1;
  Scope *sc = comp_scope_of(c, recv);
  int val = -1;
  for (int w = 0; w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    int binds = nt_is_param_kind(k) || k == NK_BlockLocalVariableNode;
    if (!binds && !nt_is_lvar_write_kind(k))
      continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    if (binds) {
      Scope *bs = comp_scope_of(c, w), *s = sc;
      for (int up = 0; s && up <= c->nscopes; up++) {
        if (s == bs) return -1;
        s = s->env_host > 0 && s->env_host <= c->nscopes ? &c->scopes[s->env_host - 1] : NULL;
      }
      continue;
    }
    if (scoped) {
      Scope *ws = comp_scope_of(c, w);
      int reaches = 0;
      for (int up = 0; ws && up <= c->nscopes && !reaches; up++) {
        reaches = ws == sc;
        ws = ws->env_host > 0 && ws->env_host <= c->nscopes ? &c->scopes[ws->env_host - 1] : NULL;
      }
      if (!reaches) continue;
    }
    if (k != NK_LocalVariableWriteNode || comp_scope_of(c, w) != sc || val >= 0)
      return -1;
    val = nt_ref(nt, w, "value");
  }
  val = nt_paren_single(nt, val);
  if (val < 0 || nt_kind(nt, val) != NK_RangeNode) return -1;
  /* callers re-emit the endpoints at the use site (take/first prefix loops),
     so both must be pure: literals or constant reads only */
  for (int e = 0; pure && e < 2; e++) {
    int ep = nt_ref(nt, val, e ? "right" : "left");
    if (ep < 0) continue;
    NodeKind ek = nt_kind(nt, ep);
    if (ek != NK_IntegerNode && ek != NK_FloatNode && ek != NK_NilNode &&
        !nt_is_const_ref_kind(ek))
      return -1;
  }
  return val;
}
int range_lit_node(Compiler *c, int recv) {
  int node = nt_paren_single(c->nt, recv);
  return nt_kind(c->nt, node) == NK_RangeNode ? node : local_sole_range_node_x(c, node, 1, 0);
}
/* ...whatever its endpoints, for a caller that reads only its shape */
int local_sole_range_shape(Compiler *c, int recv) { return local_sole_range_node_x(c, recv, 0, 0); }
/* ...passing over same-name locals of scopes that cannot reach it */
int local_sole_range_scoped(Compiler *c, int recv) { return local_sole_range_node_x(c, recv, 0, 1); }

/* A method result (`.to_sym`, `.join`, ...) or a string/symbol interpolation
   produces a fresh value that need not appear anywhere as a source literal. */
static int node_is_computed_name(const NodeTable *nt, int n) {
  const char *ty = n >= 0 ? nt_type(nt, n) : NULL;
  NodeKind k = nt_kind(nt, n);
  if (!ty) return 0;
  return k == NK_CallNode || k == NK_InterpolatedStringNode ||
  k == NK_InterpolatedSymbolNode;
}

/* An element read out of a named container (`PLAN[i]`, `PLAN.first`,
   `TABLE.fetch(k)`, `@plan[i]`) is the same kind of name a block parameter
   over that container is: one of the values the container was filled with,
   which the arm set already covers when those are literals. It was refused
   as computed, with the refusal misreading `send` itself as undefined
   (#4850). */
static int node_is_container_read(const NodeTable *nt, int n) {
  if (n < 0 || nt_kind(nt, n) != NK_CallNode) return 0;
  const char *en = nt_str(nt, n, "name");
  int er = nt_ref(nt, n, "receiver");
  NodeKind rk = er >= 0 ? nt_kind(nt, er) : NK_NONE;
  /* (`n[2..]` of a Symbol, spelled `n.to_s[2..]` by desugar_symbol_string_methods) */
  if (nt_int(nt, n, "sym_slice", 0)) return 1;
  return en && (sp_streq(en, "[]") || sp_streq(en, "first") || sp_streq(en, "last") ||
                sp_streq(en, "fetch") || sp_streq(en, "at") || sp_streq(en, "dig") ||
                sp_streq(en, "sample")) &&
         (nt_is_const_ref_kind(rk) ||
          nt_is_lvar_or_ivar_read_kind(rk));
}

/* A dynamic-send name is genuinely runtime-computed -- and so cannot be covered
   by desugar_dynamic_send's literal-derived arm set -- when it is a computed
   expression directly, or a local assigned such a computation. A bare variable
   or block parameter whose values are the program's symbol/string literals
   (`m = :upcase; x.send(m)`, `%w[a b].each { |k| x.send(k) }`) is NOT computed:
   its runtime value is one of those literals, which the arm set already covers.
   Only a computed name is rejected, so it fails loudly at build time rather than
   silently raising the wrong NoMethodError for a method the arms never built. */

/* The to_sym and intern calls that build a name: any; one of anything but a literal; or of anything but a literal or
   a local, as the element a map's block takes */
typedef enum { CONV_ANY, CONV_VALUE, CONV_CALL } ConvBuilds;
static int conv_builds(const NodeTable *nt, int call, ConvBuilds conv) {
  int r = nt_ref(nt, call, "receiver");
  NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_NONE;
  return conv == CONV_ANY || (rk != NK_NONE && !nt_is_str_or_sym_kind(rk) && (conv == CONV_VALUE || rk != NK_LocalVariableReadNode));
}
/* Does node n itself, not what is under it, build a name no literal spells: an interpolated Symbol or
   String, or a to_sym / intern of something? */
static int node_builds_name_at(const NodeTable *nt, int n, ConvBuilds conv) {
  NodeKind k = nt_kind(nt, n);
  if (k == NK_InterpolatedSymbolNode || k == NK_InterpolatedStringNode) return 1;
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    if (cn && is_symbol_conversion(cn) && conv_builds(nt, n, conv)) return 1;
    /* a String joined onto another value (`s + "="`, `s << "x"`): a name no literal spells. Two literals joined
       (`"ki" + "nd"`) are one, which the send's literals take (desugar_dynamic_send) */
    if (cn && (sp_streq(cn, "+") || sp_streq(cn, "<<") || sp_streq(cn, "concat"))) {
      int r = nt_ref(nt, n, "receiver"), an = 0;
      const int *av = nt_call_args(nt, n, &an);
      /* (either side in parentheses is the value of its last statement: `s << (log; "x")`) */
      int rv = r >= 0 ? an_paren_tail(nt, r) : -1, a0 = an == 1 && av ? an_paren_tail(nt, av[0]) : -1;
      int rs = rv >= 0 && nt_kind(nt, rv) == NK_StringNode, as = a0 >= 0 && nt_kind(nt, a0) == NK_StringNode;
      if ((rs || as) && !(rs && as && sp_streq(cn, "+"))) return 1;
    }
  }
  return 0;
}
/* ...or anything in subtree n? */
static int subtree_builds_name_at(const NodeTable *nt, int n, int depth, ConvBuilds conv) {
  if (n < 0 || depth > 64) return 0;
  if (node_builds_name_at(nt, n, conv)) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (subtree_builds_name_at(nt, _ch, depth + 1, conv)) return 1; }
  return 0;
}
static int subtree_builds_name(const NodeTable *nt, int n, int depth) { return subtree_builds_name_at(nt, n, depth, CONV_ANY); }
/* Does node x name the same container as receiver r: a local of the same
   scope, an ivar of the same class, a constant of the same name? */
static int container_same(Compiler *c, int r, int x) {
  const NodeTable *nt = c->nt;
  NodeKind rk = nt_kind(nt, r), xk = nt_kind(nt, x);
  const char *rn = nt_str(nt, r, "name"), *xn = nt_str(nt, x, "name");
  if (!rn || !xn || !sp_streq(rn, xn)) return 0;
  switch (rk) {
    case NK_LocalVariableReadNode:
      return (xk == NK_LocalVariableReadNode || xk == NK_LocalVariableWriteNode) && comp_scope_of(c, x) == comp_scope_of(c, r);
    case NK_InstanceVariableReadNode:
      return (xk == NK_InstanceVariableReadNode || xk == NK_InstanceVariableWriteNode) &&
             comp_ivar_owner(c, x) == comp_ivar_owner(c, r);
    case NK_ConstantReadNode: case NK_ConstantPathNode:
      return xk == NK_ConstantReadNode || xk == NK_ConstantPathNode || xk == NK_ConstantWriteNode;
    default:
      return 0;
  }
}
/* Is the container a read of element `arg` comes out of filled with names
   no literal spells? One whose own write builds them (`M = Hash.new { |h,
   t| h[t] = :"on_#{t}" }`, `plan = [:"on_#{x}"]`, `@tab = [...]`), or one a
   `X[k] = v`, `X << v` or `X.push(v)` stores such a name into -- the same
   container: a local of the read's scope, an ivar of its class. Then the
   element is a computed name, whose arms are every method rather than the
   literals. */
/* Does the program have a def named `name`? (the defs' names, kept for the table's node count) */
static int program_has_def_named(const NodeTable *nt, const char *name) {
  static const NodeTable *cnt; static int ccount; static ANameHash cset;
  if (cnt != nt || ccount != nt->count) {
    for (int i = 0; i < cset.n; i++) free((char *)cset.key[i]);
    anh_free(&cset); memset(&cset, 0, sizeof cset);
    cnt = nt; ccount = nt->count;
    NT_FOREACH_KIND(nt, NK_DefNode, d) {
      const char *dn = nt_str(nt, d, "name");
      if (dn && !anh_has(&cset, dn)) anh_add(&cset, sp_xstrdup(dn));
    }
  }
  return anh_has(&cset, name);
}
/* How often call_may_run_def asked for an inferred type. */
static unsigned g_may_run_typed;
/* May call n of name cn run a def of the program's? Not one on a builtin's value whose class the program gives no such
   method: every Struct has an `each` and a `map`, and `ARGV.each` is Array's beside them. A receiver not typed yet
   counts in send_name_waits (an_send_name_is_computed). */
static int call_may_run_def(Compiler *c, int n, const char *cn) {
  if (!program_has_def_named(c->nt, cn)) return 0;
  int r = nt_ref(c->nt, n, "receiver");
  if (r < 0) return 1;
  g_may_run_typed++;
  TyKind t = infer_type(c, r);
  if (t == TY_STRING || t == TY_SYMBOL || t == TY_ENUMERATOR || ty_is_array(t) || ty_is_obj_array(t) || ty_is_hash(t))
    return comp_builtin_kind_reopen_mi(c, n, t, cn) >= 0;
  if ((t == TY_UNKNOWN || t == TY_VOID || t == TY_NIL) && g_infer_optimistic) c->send_name_waits++;
  return 1;
}
/* Does subtree n call a method the program defines (`tbl(key)`, `self.class.tbl(key)`, `M.tbl(key)`, inside a
   literal Array or Hash that is then read)? Such a call answers tables built where this walk does not look. */
static int subtree_calls_program_def(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 32) return 0;
  if (nt_kind(nt, n) == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    if (cn && program_has_def_named(nt, cn)) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (subtree_calls_program_def(nt, _ch, depth + 1)) return 1; }
  return 0;
}
/* The containers whose writes the search is scanning (a read of one of them, `a = a[0]`, adds no write the scan
   of the outer one does not reach: without this each of n such writes searched all n again, depth levels deep) */
static struct { NodeKind kind; const char *name; } g_crh_path[8];
/* The containers one query has searched, by kind, name and the depth the search began at: a container asked again
   in the same query (by the next write of the local that reads it) from that depth or a shallower one holds
   nothing the first search did not find, so it answers 0 -- a chain of k copies of `b = a[0]; c = b[0]; ...`
   searched each container once, not once per path to it. */
static ANameHash g_crh_seen;
/* (the container's own scope: one local of that name in another method is not it, as container_same has it) */
static int g_crh_owner(Compiler *c, int r) {
  switch (nt_kind(c->nt, r)) {
    case NK_LocalVariableReadNode: return (int)(comp_scope_of(c, r) - c->scopes);
    case NK_InstanceVariableReadNode: return comp_ivar_owner(c, r);
    default: return -1;
  }
}
static char *g_crh_key(NodeKind kind, const char *name, int owner, int depth) {
  size_t n = strlen(name) + 40;
  char *k = sp_xmalloc(n);
  snprintf(k, n, "%d:%d:%s@%d", (int)kind, owner, name, depth);
  return k;
}
static void g_crh_seen_reset(void) {
  for (int i = 0; i < g_crh_seen.n; i++) free((char *)g_crh_seen.key[i]);
  anh_free(&g_crh_seen);
  memset(&g_crh_seen, 0, sizeof g_crh_seen);
}
/* Is node N a Range or a Regexp literal, or a read of a name (one of NAMES) some write gives one? */
static int slice_key(const NodeTable *nt, int n, const ANameHash *names) {
  while (n >= 0 && nt_kind(nt, n) == NK_ParenthesesNode) {
    int bn = 0, b = nt_ref(nt, n, "body");
    const int *bv = b >= 0 ? nt_arr(nt, b, "body", &bn) : NULL;
    n = bn == 1 ? bv[0] : -1;
  }
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  if (k == NK_RangeNode || k == NK_RegularExpressionNode) return 1;
  const char *nm = nt_is_lvar_or_ivar_read_kind(k) || nt_is_const_ref_kind(k) ? nt_str(nt, n, "name") : NULL;
  return nm && names && anh_has(names, nm);
}
/* May a boxed value read by a Range or a Regexp (by two arguments with TWO) be no String: does the program make a
   Hash with such a key, or define a `[]` or, for two, a lambda that takes them? Asked once for the program's nodes. */
static int boxed_slice_may_be_element(Compiler *c, int two) {
  static const NodeKind writes[] = { NK_LocalVariableWriteNode, NK_InstanceVariableWriteNode, NK_ConstantWriteNode, NK_ConstantPathWriteNode };
  static struct { const NodeTable *nt; unsigned gen; int nscopes, keys, own, lam; } m;
  const NodeTable *nt = c->nt;
  unsigned gen = nt_kind_gen(nt, NK_AssocNode) + nt_kind_gen(nt, NK_LambdaNode);
  if (m.nt != nt || m.gen != gen || m.nscopes != c->nscopes) {
    memset(&m, 0, sizeof m);
    m.nt = nt; m.gen = gen; m.nscopes = c->nscopes;
    ANameHash names = {0};
    for (int d = 0; d < 4; d++)
      NT_FOREACH_KIND(nt, writes[d], w) {
        const char *nm = nt_str(nt, w, "name");
        if (nm && slice_key(nt, nt_ref(nt, w, "value"), NULL) && !anh_has(&names, nm)) anh_add(&names, nm);
      }
    NT_FOREACH_KIND(nt, NK_AssocNode, x) if (slice_key(nt, nt_ref(nt, x, "key"), &names)) { m.keys = 1; break; }
    static const char *const stores[] = { "[]=", "store" };
    for (int d = 0; d < 2 && !m.keys; d++)
      for (int x = an_calls_named_first(c, stores[d]); x >= 0 && !m.keys; x = an_calls_named_next(x)) {
        int an = 0;
        const int *av = nt_call_args(nt, x, &an);
        if (an == 2 && slice_key(nt, av[0], &names)) m.keys = 1;
      }
    for (int s = 0; s < c->nscopes && !m.own; s++) if (c->scopes[s].name && sp_streq(c->scopes[s].name, "[]")) m.own = 1;
    NT_FOREACH_KIND(nt, NK_LambdaNode, x) {
      int pn = 0, p = nt_ref(nt, x, "parameters");
      if (p >= 0 && nt_kind(nt, p) == NK_BlockParametersNode) p = nt_ref(nt, p, "parameters");
      if (p >= 0) nt_arr(nt, p, "requireds", &pn);
      if (pn == 2) { m.lam = 1; break; }
    }
    anh_free(&names);
  }
  return m.own || (two ? m.lam : m.keys);
}
/* Is `x[...]` (node_is_container_read) no element of a container but a new
   String, which no literal spells: a read of a String, a Symbol or a
   MatchData, or of a value of no known type by a Range, a Regexp or two
   arguments (a boxed value only where the program makes nothing else such a
   read finds an element of)? `s["lit"]` is the literal. A receiver or an index not typed yet
   counts in send_name_waits (an_send_name_is_computed). */
static int list_names_from_outside(Compiler *c, int n, int depth);
static int list_hands_outside_name(Compiler *c, int n);
static int read_makes_string(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, n, "receiver"), an = 0;
  const int *av = nt_call_args(nt, n, &an);
  TyKind rt = infer_type(c, r);
  if (rt == TY_STRING || (ty_is_object(rt) && class_is_string_sub(c, ty_object_class(rt))))
    return !(an == 1 && nt_kind(nt, av[0]) == NK_StringNode);
  if (rt == TY_SYMBOL || rt == TY_MATCHDATA) return 1;
  int untyped = rt == TY_UNKNOWN || rt == TY_VOID || rt == TY_NIL;
  if (!sp_streq(nt_str(nt, n, "name"), "[]") || (!untyped && !ty_is_untyped(rt))) {
    if (untyped && g_infer_optimistic) c->send_name_waits++;
    return 0;
  }
  if (untyped && g_infer_optimistic) { c->send_name_waits++; return 0; }   /* (a Hash with a Range key, a class's own `[]`) */
  if (an == 2) return untyped || !boxed_slice_may_be_element(c, 1);
  TyKind at = an == 1 ? infer_type(c, av[0]) : TY_POLY;
  if (an == 1 && (nt_kind(nt, av[0]) == NK_RangeNode || at == TY_RANGE || at == TY_REGEX)) return untyped || !boxed_slice_may_be_element(c, 0);
  if (at == TY_UNKNOWN && g_infer_optimistic) c->send_name_waits++;
  return 0;
}
/* ---- names an iteration hands its block, and names from outside the program ---- */
static int name_eq(const NodeTable *nt, int n, const char *s) {
  const char *nm = nt_str(nt, n, "name");
  return nm && sp_streq(nm, s);
}
/* The value of block (or def) n's last statement, or -1 */
static int body_tail_value(const NodeTable *nt, int n) {
  int b = n >= 0 ? nt_ref(nt, n, "body") : -1, bn = 0;
  if (b < 0) return -1;
  if (nt_kind(nt, b) != NK_StatementsNode) return an_paren_tail(nt, b);
  const int *bv = nt_arr(nt, b, "body", &bn);
  return bn > 0 ? an_paren_tail(nt, bv[bn - 1]) : -1;
}
/* A call that answers its receiver's elements, or some of them, under the names they have */
static int list_call_keeps_names(const char *cn) {
  static const char *const K[] = {
    "select", "filter", "reject", "sort", "sort_by", "uniq", "compact", "reverse", "to_a", "entries", "to_ary", "dup",
    "clone", "freeze", "itself", "take", "drop", "take_while", "drop_while", "shuffle", "rotate", "grep", "grep_v",
    "each_with_index", "with_index", "each", "each_entry", "each_pair", "lazy", "to_set", "sample", "slice", "first",
    "last", "min", "max", "-", "&", "|", "+", "concat", "partition", "each_slice", "each_cons", "flatten", "values_at",
    "tap", "find_all", "push", "append", "unshift", "prepend", "[]", "to_h", "to_hash", "keys", "values", NULL };
  return str_in(cn, K);
}
/* Is n the environment: ENV, or the snapshot an ENV iteration reads (desugar_env_enum)? Both halves of its pairs come
   from outside the program. */
static int node_is_env(const NodeTable *nt, int n) {
  if (nt_is_const_ref_kind(nt_kind(nt, n))) return name_eq(nt, n, "ENV");
  return nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && name_eq(nt, n, "__env_to_h");
}
/* A conversion that keeps a name's spelling */
static int name_call_keeps_spelling(const char *cn) {
  static const char *const K[] = { "to_sym", "intern", "to_s", "to_str", "itself", "freeze", "dup", "clone", "id2name", "name", NULL };
  return str_in(cn, K);
}
/* The containers one question has looked into: a name read again (`a = a.sort`, two methods that hand each other a
   list) holds nothing the first look did not find */
static ANameHash g_ino_seen;
static int g_ino_open;
/* The variables list_hands_outside_name answered no for: g_ino_clean where no inferred type was asked, kept until the
   program's nodes, scopes or classes change; g_ino_clean_now where one was (it may still change), kept while one
   container search runs. */
static ANameHash g_ino_clean, g_ino_clean_now;
static int g_ino_searching;
static void ino_names_free(ANameHash *h) {
  for (int i = 0; i < h->n; i++) free((char *)h->key[i]);
  anh_free(h);
  memset(h, 0, sizeof *h);
}
static void ino_clean_fresh(Compiler *c) {
  static const NodeTable *nt;
  static int count, nclasses;
  static unsigned scopes;
  static NtStamp st;
  if (nt == c->nt && count == c->nt->count && nclasses == c->nclasses && scopes == c->scope_edit_gen &&
      nt_stamp_holds(nt, st)) return;
  nt = c->nt; count = nt->count; nclasses = c->nclasses; scopes = c->scope_edit_gen; st = nt_stamp(nt);
  ino_names_free(&g_ino_clean);
}
/* (seen from this depth or a shallower one, whose reach was as long; seen only from deeper, where the depth cap cut
   the walk short: again, from here) */
static int ino_enter(Compiler *c, int r, int idx, int depth) {
  static int *from, cap;   /* the depth each entry of g_ino_seen was last walked from */
  int o = nt_kind(c->nt, r) == NK_LocalVariableReadNode ? (int)(comp_scope_of(c, r) - c->scopes)
        : nt_kind(c->nt, r) == NK_InstanceVariableReadNode ? comp_ivar_owner(c, r) : -1;
  char *k = g_crh_key(nt_kind(c->nt, r), nt_str(c->nt, r, "name"), o, idx + 8);
  int at = anh_find(&g_ino_seen, k);
  if (at >= 0) {
    free(k);
    if (from[at] <= depth) return 0;
    from[at] = depth;
    return 1;
  }
  anh_add(&g_ino_seen, k);
  if (cap < g_ino_seen.cap) { cap = g_ino_seen.cap; from = sp_xrealloc(from, sizeof *from * (size_t)cap); }
  from[g_ino_seen.n - 1] = depth;
  return 1;
}
/* The same for the program methods named cn, whose answer is the depth's too: many that hand on each other's
   (`def names = @inner.names`) are asked once a depth, not once a path */
static int ino_enter_defs(const char *cn, int idx, int depth) {
  char *k = g_crh_key(NK_DefNode, cn, depth, idx + 8);
  if (anh_has(&g_ino_seen, k)) { free(k); return 0; }
  anh_add(&g_ino_seen, k);
  return 1;
}
static void ino_close(void) {
  for (int i = 0; i < g_ino_seen.n; i++) free((char *)g_ino_seen.key[i]);
  anh_free(&g_ino_seen);
  memset(&g_ino_seen, 0, sizeof g_ino_seen);
}
/* The argument index of the method parameter local read r reads (with no write of it), or -1; *sc its scope */
static int read_param_index(Compiler *c, int r, Scope **sc) {
  const char *vn = nt_str(c->nt, r, "name");
  Scope *s = comp_scope_of(c, r);
  *sc = s;
  if (!vn || !s || !s->name || s->def_node < 0) return -1;
  LocalVar *lv = scope_local(s, vn);
  if (!lv || !lv->is_param) return -1;
  for (int k = 0; k < s->nparams; k++)
    if (s->pnames[k] && sp_streq(s->pnames[k], vn))
      return (s->rest_idx >= 0 && k >= s->rest_idx) || (s->kwrest_idx >= 0 && k >= s->kwrest_idx) ? -1 : k;
  return -1;
}
/* Is local read n bound to a list of such names other than by a plain write: a `*rest`, or, with no write (nw), a
   parameter a caller hands one? */
static int local_bound_to_outside(Compiler *c, int n, int nw, int depth) {
  const NodeTable *nt = c->nt;
  /* (`cmd, *names = ARGV`) */
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, mw) {
    int rest = nt_ref(nt, mw, "rest"), e = rest >= 0 && nt_kind(nt, rest) == NK_SplatNode ? nt_ref(nt, rest, "expression") : -1;
    if (e >= 0 && name_eq(nt, e, nt_str(nt, n, "name")) && comp_scope_of(c, mw) == comp_scope_of(c, n) &&
        list_names_from_outside(c, nt_ref(nt, mw, "value"), depth + 1)) return 1;
  }
  Scope *sc; int pi = nw ? -1 : read_param_index(c, n, &sc);
  if (pi < 0) return 0;
  const char *cs[2] = { sc->name, sp_streq(sc->name, "initialize") ? "new" : NULL };
  for (int ci = 0; ci < 2 && cs[ci]; ci++)
    for (int id = an_calls_named_first(c, cs[ci]); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode || !name_eq(nt, id, cs[ci])) continue;
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      if (pi < an && !nt_is_nonpos_arg_kind(nt_kind(nt, av[pi])) && list_names_from_outside(c, av[pi], depth + 2)) return 1;
    }
  return 0;
}
/* Does list n hold names from outside the program's text: ARGV, the pieces of a String (`split`, `readlines`, `scan`),
   or a list of methods (`o.methods`, whose names a def or an attr_* gives and no literal need spell)? Read through
   the calls that keep the names, a variable's writes, a parameter's callers and a program method's answer. */
static int list_names_from_outside(Compiler *c, int n, int depth) {
  static const char *const OUT[] = {
    "split", "lines", "each_line", "readlines", "chars", "each_char", "scan", "foreach",
    "methods", "public_methods", "singleton_methods", "instance_methods", "public_instance_methods", NULL };
  const NodeTable *nt = c->nt;
  n = n >= 0 ? an_paren_tail(nt, n) : -1;
  if (n < 0 || depth > 8) return 0;
  if (node_is_env(nt, n)) return 1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_GlobalVariableReadNode) return name_eq(nt, n, "$*");
  if (k == NK_ArrayNode) {   /* (`[*ARGV]`) */
    int en = 0; const int *ev = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++)
      if (nt_kind(nt, ev[i]) == NK_SplatNode && list_names_from_outside(c, nt_ref(nt, ev[i], "expression"), depth + 1)) return 1;
    return 0;
  }
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver"), an = 0;
    const int *av = nt_call_args(nt, n, &an);
    if (!cn) return 0;
    if (call_may_run_def(c, n, cn)) {
      if (!ino_enter_defs(cn, -3, depth)) return 0;
      NT_FOREACH_KIND(nt, NK_DefNode, d)
        if (name_eq(nt, d, cn) && list_names_from_outside(c, body_tail_value(nt, d), depth + 2)) return 1;
      return 0;
    }
    if (sp_streq(cn, "[]")) return 0;   /* (most of what a container search asks of: none of the names below) */
    if (str_in(cn, OUT)) return 1;
    int blk = nt_ref(nt, n, "block");
    if ((sp_streq(cn, "map") || sp_streq(cn, "collect")) && blk >= 0) {
      /* (`map(&:to_sym)`; the block of a map is asked by iter_hands_computed) */
      int e = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
      return e >= 0 && nt_kind(nt, e) == NK_SymbolNode && list_names_from_outside(c, r, depth + 1);
    }
    if (!list_call_keeps_names(cn) || r < 0) return 0;
    if (list_names_from_outside(c, r, depth + 1)) return 1;
    if (sp_streq(cn, "+") || sp_streq(cn, "|") || sp_streq(cn, "concat"))
      for (int i = 0; i < an; i++) if (list_names_from_outside(c, av[i], depth + 1)) return 1;
    return 0;
  }
  if (nt_is_const_ref_kind(k) && name_eq(nt, n, "ARGV")) return 1;
  if (!nt_is_const_ref_kind(k) && !nt_is_lvar_or_ivar_read_kind(k)) return 0;
  if (!nt_str(nt, n, "name") || !ino_enter(c, n, -3, depth)) return 0;
  if (k == NK_LocalVariableReadNode) {
    int nw = 0;
    for (int w = an_local_writes_named_first(c, nt_str(nt, n, "name")); w >= 0; w = an_local_writes_named_next(w)) {
      if (!container_same(c, n, w)) continue;
      nw++;
      if (list_names_from_outside(c, nt_ref(nt, w, "value"), depth + 1)) return 1;
    }
    return local_bound_to_outside(c, n, nw, depth);
  }
  int nw = 0;
  const int *ws = nt_nodes_of_kind(nt, k == NK_InstanceVariableReadNode ? NK_InstanceVariableWriteNode : NK_ConstantWriteNode, &nw);
  for (int i = 0; i < nw; i++)
    if (container_same(c, n, ws[i]) && list_names_from_outside(c, nt_ref(nt, ws[i], "value"), depth + 1)) return 1;
  return 0;
}
/* list_names_from_outside as a question of its own. (A send with no table for its receiver reads such a name as one of
   the program's literals, as it does a capture's: dsend_slice_as_element) */
static int list_hands_outside_name(Compiler *c, int n) {
  if (c->send_slices_read == 1) return 0;
  /* (a container search asks this of the same variable once per write of the one that reads it, and once more for each
     send: a variable that handed none is not walked again) */
  char *clean = NULL;
  if (!g_ino_open) {
    int v = n >= 0 ? an_paren_tail(c->nt, n) : -1;
    NodeKind k = v >= 0 ? nt_kind(c->nt, v) : NK_NONE;
    if ((nt_is_const_ref_kind(k) || nt_is_lvar_or_ivar_read_kind(k)) && nt_str(c->nt, v, "name")) {
      ino_clean_fresh(c);
      clean = g_crh_key(k, nt_str(c->nt, v, "name"), g_crh_owner(c, v), 0);
      if (anh_has(&g_ino_clean, clean) || anh_has(&g_ino_clean_now, clean)) { free(clean); return 0; }
    }
  }
  int open = g_ino_open++;
  unsigned typed = g_may_run_typed;
  int r = list_names_from_outside(c, n, 0);
  g_ino_open = open;
  if (!open) ino_close();
  if (clean && !r && typed == g_may_run_typed) anh_add(&g_ino_clean, clean);
  else if (clean && !r && g_ino_searching) anh_add(&g_ino_clean_now, clean);
  else free(clean);
  return r;
}
/* Is stored value n, or an element of the literal n, a name from outside (`{ cmd: ARGV[0] }`,
   `opts[:cmd] = ARGV.shift`, `opts[:cmd] = gets.chomp`)? */
static int stores_outside_name(Compiler *c, int n, int depth) {
  static const char *const LINE[] = { "gets", "readline", "getenv", NULL };
  static const char *const TRIM[] = { "chomp", "strip", "downcase", "tr", NULL };
  static const char *const TAKE[] = { "shift", "pop", "delete_at", "dig", "at", "sample", NULL };
  if (c->send_slices_read == 1) return 0;
  const NodeTable *nt = c->nt;
  n = n >= 0 ? an_paren_tail(nt, n) : -1;
  if (n < 0 || depth > 4) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ArrayNode || k == NK_HashNode) {
    int en = 0; const int *ev = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++)
      if (stores_outside_name(c, nt_kind(nt, ev[i]) == NK_AssocNode ? nt_ref(nt, ev[i], "value") : ev[i], depth + 1)) return 1;
    return 0;
  }
  if (k == NK_OrNode || k == NK_AndNode)
    return stores_outside_name(c, nt_ref(nt, n, "left"), depth + 1) || stores_outside_name(c, nt_ref(nt, n, "right"), depth + 1);
  const char *cn = k == NK_CallNode ? nt_str(nt, n, "name") : NULL;
  if (!cn || call_may_run_def(c, n, cn)) return 0;
  int r = nt_ref(nt, n, "receiver");
  if (r >= 0 && sp_streq(cn, "[]")) return node_is_container_read(nt, n) && list_hands_outside_name(c, r);
  if (str_in(cn, LINE)) return 1;
  if (r < 0) return 0;
  if (name_call_keeps_spelling(cn) || str_in(cn, TRIM)) return stores_outside_name(c, r, depth + 1);
  return (node_is_container_read(nt, n) || str_in(cn, TAKE)) && list_hands_outside_name(c, r);
}
static int subtree_has_next_or_break(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 64) return 1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_NextNode || k == NK_BreakNode) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (subtree_has_next_or_break(nt, ch, depth + 1)) return 1;
  return 0;
}
typedef struct { Compiler *c; int computed; } FetchFallbackCheck;
static int fetch_fallback_leaf(const VpLeaf *leaf, void *ud) {
  FetchFallbackCheck *fc = ud;
  const NodeTable *nt = fc->c->nt;
  if (leaf->kind == VPK_NIL) return 0;
  if (leaf->kind != VPK_EXPR || leaf->node < 0) { fc->computed = 1; return 1; }
  NodeKind lk = nt_kind(nt, leaf->node);
  if (lk == NK_SymbolNode || lk == NK_StringNode || lk == NK_NilNode ||
      lk == NK_TrueNode || lk == NK_FalseNode || lk == NK_IntegerNode ||
      lk == NK_FloatNode || lk == NK_ReturnNode)
    return 0;
  if (cplan_kernel_diverges(fc->c, leaf->node, -1, -1)) return 0;
  fc->computed = 1;
  return 1;
}
static int fetch_value_is_computed(Compiler *c, int node) {
  if (node < 0) return 0;
  FetchFallbackCheck fc = { c, 0 };
  for_each_value_position(c->nt, node, VP_BEGIN_BOTH, fetch_fallback_leaf, &fc);
  return fc.computed;
}
/* A `fetch` fallback (second argument, splat, or block whose value position is
   a runtime expression) can return a method name outside the container. */
static int fetch_fallback_is_computed(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  const char *en = nt_str(nt, arg, "name");
  if (!en || !sp_streq(en, "fetch")) return 0;
  int an = 0;
  const int *av = nt_call_args(nt, arg, &an);
  for (int i = 0; i < an; i++)
    if (nt_kind(nt, av[i]) == NK_SplatNode || nt_kind(nt, av[i]) == NK_KeywordHashNode) return 1;
  if (an > 2) return 1;
  int blk = nt_ref(nt, arg, "block");
  if (blk >= 0) {
    if (nt_kind(nt, blk) != NK_BlockNode) return 1;
    int body = nt_ref(nt, blk, "body");
    if (body >= 0 && (subtree_has_next_or_break(nt, body, 0) || fetch_value_is_computed(c, body))) return 1;
  }
  if (an == 2 && fetch_value_is_computed(c, av[1])) return 1;
  return 0;
}
typedef struct {
  const NodeTable *nt;
  NtStamp st;
  int count, ndropped, any_dyn;
  ANameHash names;
  int *sole_w;
  unsigned char *builds;
  int cap;
} ConstTableWrites;
static void ctw_note(ConstTableWrites *m, const char *nm, int plain_w, int builds) {
  if (!nm) return;
  int k = anh_find(&m->names, nm);
  if (k < 0) {
    anh_add(&m->names, nm);
    k = m->names.n - 1;
    if (k >= m->cap) {
      int ncap = m->cap ? m->cap * 2 : 64;
      m->sole_w = sp_xrealloc(m->sole_w, sizeof(int) * (size_t)ncap);
      m->builds = sp_xrealloc(m->builds, (size_t)ncap);
      m->cap = ncap;
    }
    m->sole_w[k] = plain_w;
    m->builds[k] = (unsigned char)(builds ? 1 : 0);
  }
  else {
    m->sole_w[k] = -1;
    if (builds) m->builds[k] = 1;
  }
}
/* Per-name summary of constant writes, headers, multiple-assignment targets,
   and `const_set`/`remove_const` calls, cached for the current NodeTable. */
static const ConstTableWrites *const_table_writes_of(Compiler *c) {
  static ConstTableWrites m;
  const NodeTable *nt = c->nt;
  if (m.nt == nt && m.count == nt->count && m.ndropped == nt->ndropped_targets && nt_stamp_holds(nt, m.st))
    return &m;
  anh_free(&m.names); memset(&m.names, 0, sizeof m.names);
  m.nt = nt; m.count = nt->count; m.ndropped = nt->ndropped_targets; m.st = nt_stamp(nt); m.any_dyn = 0;
  const int *par = comp_parent_map(c);
  if (an_const_set_any(nt, par, nt->count) || program_has_def_named(nt, "const_missing"))
    m.any_dyn = 1;
  static const NodeKind wk[] = {
    NK_ConstantWriteNode, NK_ConstantTargetNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
    NK_ConstantOperatorWriteNode, NK_ConstantPathWriteNode, NK_ConstantPathTargetNode,
    NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode,
    NK_ClassNode, NK_ModuleNode
  };
  for (size_t q = 0; q < sizeof wk / sizeof *wk; q++) {
    NodeKind k = wk[q];
    NT_FOREACH_KIND(nt, k, w) {
      int t = nt_ref(nt, w, nt_is_class_or_mod_kind(k) ? "constant_path" : "target");
      const char *nm = t >= 0 ? nt_str(nt, t, "name") : nt_str(nt, w, "name");
      int rhs = -1;
      if (k == NK_ConstantTargetNode || k == NK_ConstantPathTargetNode) {
        for (int p = w < nt->count ? par[w] : -1; p >= 0; p = par[p])
          if (nt_kind(nt, p) == NK_MultiWriteNode) { rhs = nt_ref(nt, p, "value"); break; }
      }
      else if (!nt_is_class_or_mod_kind(k))
        rhs = nt_ref(nt, w, "value");
      int b = rhs >= 0 && subtree_builds_name(nt, rhs, 0);
      ctw_note(&m, nm, k == NK_ConstantWriteNode ? w : -1, b);
    }
  }
  for (int i = 0; i < nt->ndropped_targets; i++) {
    int t = nt->dropped_targets[i];
    if (t >= 0) ctw_note(&m, nt_str(nt, t, "name"), -1, 0);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, w) {
    const char *cn = NULL;
    if (an_const_set_call(nt, w, &cn)) {
      if (cn) ctw_note(&m, cn, -1, subtree_builds_name(nt, w, 0));
      else m.any_dyn = 1;
    }
  }
  return &m;
}
/* A frozen literal array or hash of symbols whose `freeze` and read method are
   the builtin implementations. */
static int frozen_symbol_table(Compiler *c, int v, int arg, int r) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || !sp_streq(nt_str(nt, v, "name"), "freeze") ||
      nt_ref(nt, v, "arguments") >= 0 || nt_ref(nt, v, "block") >= 0 ||
      program_has_def_named(nt, "freeze")) return 0;
  int lit = nt_ref(nt, v, "receiver"), n = 0;
  NodeKind kind = lit >= 0 ? nt_kind(nt, lit) : NK_NONE;
  if (kind != NK_HashNode && kind != NK_ArrayNode) return 0;
  TyKind tbl_ty = kind == NK_HashNode ? TY_POLY_POLY_HASH : TY_POLY_ARRAY;
  const char *en = nt_str(nt, arg, "name");
  if (an_builtin_reopen_answers(c, v, "freeze", lit, tbl_ty, 0) ||
      an_builtin_reopen_answers(c, arg, en, r, tbl_ty, 0)) return 0;
  if (en && sp_streq(en, "dig") && an_builtin_reopen_answers(c, arg, "dig", r, TY_SYMBOL, 0)) return 0;
  const int *ev = nt_arr(nt, lit, "elements", &n);
  for (int i = 0; i < n; i++) {
    int value = ev[i];
    if (kind == NK_HashNode) {
      if (nt_kind(nt, value) != NK_AssocNode) return 0;
      value = nt_ref(nt, value, "value");
    }
    if (value < 0 || nt_kind(nt, value) != NK_SymbolNode) return 0;
  }
  return n > 0;
}
static int container_read_holds_computed_at(Compiler *c, int arg, int depth) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, arg, "receiver");
  if (r < 0 || !nt_str(nt, r, "name") || depth > 4) return 0;
  if (!c->send_slices_read && read_makes_string(c, arg)) return 1;
  if (fetch_fallback_is_computed(c, arg)) return 1;
  if (nt_kind(nt, r) == NK_CallNode) return 0;   /* (a Symbol's slice) */
  for (int k = 0; k < depth && k < 8; k++)
    if (g_crh_path[k].kind == nt_kind(nt, r) && sp_streq(g_crh_path[k].name, nt_str(nt, r, "name")))
      return depth > 0 && list_hands_outside_name(c, r);   /* (another scope's, it may be) */
  if (depth < 8) { g_crh_path[depth].kind = nt_kind(nt, r); g_crh_path[depth].name = nt_str(nt, r, "name"); }
  /* (searched before from this depth or a shallower one, whose reach was as long: nothing more here; searched only
     from deeper, where the depth cap cut the search short: again, from here) */
  { const char *rn = nt_str(nt, r, "name");
    for (int d = 0; d <= depth; d++) {
      char *k = g_crh_key(nt_kind(nt, r), rn, g_crh_owner(c, r), d);
      int hit = anh_has(&g_crh_seen, k);
      free(k);
      if (hit) return 0;
    }
    anh_add(&g_crh_seen, g_crh_key(nt_kind(nt, r), rn, g_crh_owner(c, r), depth)); }
  /* (a container another one's write reads, asked here once and not at each such write; the outermost is asked by
     container_read_holds_computed) */
  int local = nt_kind(nt, r) == NK_LocalVariableReadNode;   /* (a local's writes are asked as they are scanned below) */
  if (depth > 0 && !local && list_hands_outside_name(c, r)) return 1;
  /* the container's own writes (`M = {...}`, `plan = [:"on_#{x}"]`,
     `@tab = [...]`) */
  /* (the writes of a local come off the index of local writes by name, not a walk over every write) */
  NodeKind rk = nt_kind(nt, r);
  if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) {
    const char *rn = nt_str(nt, r, "name");
    const ConstTableWrites *ctw = const_table_writes_of(c);
    int ck = anh_find(&ctw->names, rn);
    if (ck >= 0 && ctw->builds[ck]) return 1;
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, cw)
      if (container_same(c, r, cw) && stores_outside_name(c, nt_ref(nt, cw, "value"), 0)) return 1;
    if (ck >= 0 && !ctw->any_dyn && !builtin_const_name(rn) &&
        an_calls_named_first(c, "autoload") < 0 && ctw->sole_w[ck] >= 0 &&
        frozen_symbol_table(c, nt_ref(nt, ctw->sole_w[ck], "value"), arg, r))
      return 0;
  }
  else {
    int w = rk == NK_LocalVariableReadNode ? an_local_writes_named_first(c, nt_str(nt, r, "name")) : -1;
    int wk = rk == NK_LocalVariableReadNode ? NK_LocalVariableWriteNode : NK_InstanceVariableWriteNode;
    int wi = 0, nw = 0, bound = 0; const int *ws = NULL;
    int own_get = local && program_has_def_named(nt, "[]");
    if (rk != NK_LocalVariableReadNode) ws = nt_nodes_of_kind(nt, (NodeKind)wk, &nw);
    for (;;) {
      int wn;
      if (rk == NK_LocalVariableReadNode) { if (w < 0) break; wn = w; w = an_local_writes_named_next(w); }
      else { if (wi >= nw) break; wn = ws[wi++]; }
      if (container_same(c, r, wn)) {
        int wv = nt_ref(nt, wn, "value");
        bound++;
        int read = wk == NK_LocalVariableWriteNode && wv >= 0 && node_is_container_read(nt, wv);
        /* (`pr = tb[key]`: `tb` is searched below, and asked there for names from outside) */
        int from = read && depth < 4 && sp_streq(nt_str(nt, wv, "name"), "[]") ? nt_ref(nt, wv, "receiver") : -1;
        int below = from >= 0 && nt_kind(nt, from) != NK_CallNode && nt_str(nt, from, "name");
        if (subtree_builds_name(nt, wv, 0) || (!below && stores_outside_name(c, wv, 0))) return 1;
        if (local && (!below || own_get) && list_hands_outside_name(c, wv)) return 1;
        /* a local read out of a method's result (`pr = self.class.table[key]`, `pr = tbl(key)`,
           `pr = [M.tbl(key)].first`): the names are whatever that method's tables hold, built where this walk does
           not look */
        if (wk == NK_LocalVariableWriteNode && subtree_calls_program_def(nt, wv, 0)) return 1;
        /* ... or a call on a call's result (`pr = @tb[:x][key]`, `pr = obj.tb[key]` for an attr_reader) */
        if (wk == NK_LocalVariableWriteNode && wv >= 0 && nt_kind(nt, wv) == NK_CallNode) {
          int wr = nt_ref(nt, wv, "receiver");
          if (wr >= 0 && nt_kind(nt, wr) == NK_CallNode && nt_ref(nt, wr, "receiver") >= 0) return 1;
        }
        /* ... or out of another container (`pr = @tb[key]`, `pr = TB[key]`): the names that one holds */
        if (read && container_read_holds_computed_at(c, wv, depth + 1)) return 1;
      }
    }
    if (local && c->send_slices_read != 1) {
      int open = g_ino_open++;
      int res = local_bound_to_outside(c, r, bound, 0);
      g_ino_open = open;
      if (!open) ino_close();
      if (res) return 1;
    }
  }
  /* ... and the elements stored into it (`X[k] = v`, `X << v`, `X.push(v)`) */
  static const char *const stores[] = { "[]=", "<<", "push", "unshift" };
  for (int si = 0; si < 4; si++)
    for (int sc = an_calls_named_first(c, stores[si]); sc >= 0; sc = an_calls_named_next(sc)) {
      if (nt_kind(nt, sc) != NK_CallNode) continue;
      const char *cn = nt_str(nt, sc, "name");
      if (!cn || !sp_streq(cn, stores[si])) continue;
      int wr = nt_ref(nt, sc, "receiver");
      /* (a store into a method's result, `Box.new(@tab).v[t] = n`, may be into
         this container, handed out where this walk does not follow it) */
      if (wr < 0 || (!container_same(c, r, wr) && nt_kind(nt, wr) != NK_CallNode)) continue;
      int an; const int *av = nt_call_args(nt, sc, &an);
      if (an >= 1 && (subtree_builds_name(nt, av[an - 1], 0) || stores_outside_name(c, av[an - 1], 0))) return 1;
    }
  return 0;
}
static int container_read_holds_computed(Compiler *c, int arg) {
  /* (`ARGV[0]`, `words = line.split; words.first`: no literal need spell it) */
  int r = nt_ref(c->nt, arg, "receiver");
  if (r >= 0 && nt_kind(c->nt, r) != NK_LocalVariableReadNode && list_hands_outside_name(c, r)) return 1;
  g_crh_seen_reset();
  int held = g_ino_searching++;
  int res = container_read_holds_computed_at(c, arg, 0);
  g_ino_searching = held;
  if (!held) ino_names_free(&g_ino_clean_now);
  g_crh_seen_reset();
  return res;
}
/* Is value n a name no literal spells: computed itself, an element of a
   container holding such names, or a variable holding one. A conditional,
   a sequence, a begin or a write (`c ? "x" : "on_#{ev}"`, `(f; n)`,
   `(n || "z")`, `(x = n)`) is the names of its value positions: each
   position is asked, and one that may be computed makes the whole so. */
/* Does n build an object of the program's that is no name: `X.new(...)`
   for X a class of the program's with no `new` of its own, no String or
   Symbol above it, in a program that defines no `to_str`? Handed to `send`
   it raises TypeError (it is neither a Symbol nor a String) and names no
   method, so a caller's argument of that form makes no name computed
   (`build(Audit.new)` beside `build(:hello)`). */
/* class_builtin_superclass_name is declared in compiler.h. */
static int node_builds_unnamed_object(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_CallNode || !nt_name_is(nt, n, SYM_NEW)) return 0;
  int r = nt_ref(nt, n, "receiver");
  if (r < 0 || !nt_is_const_ref_kind(nt_kind(nt, r))) return 0;
  int k = const_node_class_index(c, r);
  if (k < 0 || k >= c->nclasses || comp_class_is_module(c, &c->classes[k]) || is_builtin_reopen_name(c->classes[k].name))
    return 0;
  const char *bs = class_builtin_superclass_name(c, k);
  if (bs && (sp_streq(bs, "String") || sp_streq(bs, "Symbol"))) return 0;
  if (call_target(c, n, k, "new", CT_CMETHOD, NULL) >= 0) return 0;
  return !an_user_defines_method(c, "to_str");
}
/* Is the parameter `vn` of the method owning `arg` handed a computed name by
   a caller (#8592)? `handle(name) = public_send(name)` called with
   `"on_#{ev}".to_sym` reaches names no literal spells, so its send takes the
   complete arm set a computed name takes. A caller's argument that is itself
   a parameter asks the same of its own callers, a few levels deep. Complete
   (non-capped, non-cycle-tainted) answers are memoized per (scope, parameter)
   and dropped when the node table grew. */
static int param_handed_computed_name(VoWalk *w, Compiler *c, int arg, const char *vn, int depth) {
  const NodeTable *nt = c->nt;
  Scope *sc = comp_scope_of(c, arg);
  if (!sc || !sc->name || sc->def_node < 0) return 0;
  LocalVar *lv = scope_local(sc, vn);
  if (!lv || !lv->is_param) return 0;
  int pi = -1;
  for (int k = 0; k < sc->nparams; k++)
    if (sc->pnames[k] && sp_streq(sc->pnames[k], vn)) { pi = k; break; }
  /* a positional parameter ahead of any rest: its argument sits at its index */
  if (pi < 0 || (sc->rest_idx >= 0 && pi >= sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx)) return 0;
  int si = (int)(sc - c->scopes);
  int key = pi < 64 ? si * 64 + pi : -1;
  if (c->send_param_memo && (c->send_param_memo_nodes != nt->count || c->send_param_memo_n < c->nscopes * 64)) {
    free(c->send_param_memo); c->send_param_memo = NULL;
  }
  if (!c->send_param_memo) {
    c->send_param_memo_n = c->nscopes * 64;
    c->send_param_memo = sp_xcalloc((size_t)c->send_param_memo_n, 1);
    c->send_param_memo_nodes = nt->count;
  }
  if (key >= 0 && !c->send_slices_read && c->send_param_memo && c->send_param_memo[key]) return c->send_param_memo[key] == 2;
  VoMemo *m = vo_walk_memo(w);
  VoFrame fr;
  VoProbe pr = vo_pred_enter(m, vo_key_param(si, pi), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  int res = 0;
  /* the calls of the method's name, off the calls-by-name index: every
     call of the program was read for each parameter asked about. An
     initialize's callers are the `new` calls, whose arguments it takes */
  const char *cnames[2] = { sc->name, sp_streq(sc->name, "initialize") ? "new" : NULL };
  for (int ci = 0; ci < 2 && cnames[ci] && !res; ci++)
  for (int id = an_calls_named_first(c, cnames[ci]); id >= 0 && !res; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, cnames[ci])) continue;
    int a = nt_ref(nt, id, "arguments");
    int an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    /* (`run(*ARGV)`: the parameter takes a piece of the list) */
    for (int i = 0; i <= pi && i < an && !res; i++)
      if (nt_kind(nt, av[i]) == NK_SplatNode && list_hands_outside_name(c, nt_ref(nt, av[i], "expression"))) res = 1;
    if (pi >= an || res) continue;
    int x = av[pi];
    /* A dynamic send's method_missing arm (`recv.method_missing(name.to_sym,
       *rest)`, dsend_mm) hands the method_missing of the classes its receiver
       may hold the send's own name: one of another class's reads nothing
       from it, and the name is as computed as the send's, which a variable
       holding the program's literals is not. Read as its to_sym, a literal
       name made every forwarding method_missing's send computed, and one on
       a receiver of no known class passed the arm cap and was refused. */
    int mm_hop = 0;   /* x is the send's own name, read at this depth: the hop costs none */
    if (nt_pass_flag(nt, id, NT_PF_DSEND_MM)) {
      int ts = av[0], reaches = 0;
      for (const char *p = nt_str(nt, ts, "dsend_mm_classes"); p && *p && !reaches; p = strchr(p, ',') ? strchr(p, ',') + 1 : "") {
        int k = atoi(p);
        if (k >= 0 && k < c->nclasses && call_target(c, id, k, cnames[ci], CT_METHODS, NULL) == si) reaches = 1;
      }
      /* (a class's own method_missing, on its class side) */
      { const char *p = nt_str(nt, ts, "dsend_mm_cclasses");
        int k = p && *p ? atoi(p) : -1;
        if (k >= 0 && k < c->nclasses && call_target(c, id, k, cnames[ci], CT_CMETHOD, NULL) == si) reaches = 1; }
      if (!reaches) continue;
      if (x == ts) { x = nt_ref(nt, ts, "receiver"); mm_hop = 1; }
    }
    NodeKind xk = nt_kind(nt, x);
    if (nt_is_nonpos_arg_kind(xk)) continue;
    if (vo_walk_node(w, x, mm_hop ? depth : depth + 1)) res = 1;
  }
  int r = vo_pred_leave(m, &fr, res);
  /* Cache only proven complete (non-capped, non-cycle-tainted) results so
     depth-capped or SCC-internal answers cannot poison future queries, nor
     a no of a walk that met a value not typed yet: the walk's own memo may
     have answered a caller's part of it. */
  unsigned char st = m->entries[fr.slot].state;
  if ((st == VOS_TRUE_COMPLETE || st == VOS_FALSE_COMPLETE) &&
      (res || c->send_name_waits_from == c->send_name_waits) && !c->send_slices_read &&
      key >= 0 && c->send_param_memo && c->send_param_memo_nodes == nt->count && key < c->send_param_memo_n)
    c->send_param_memo[key] = (st == VOS_TRUE_COMPLETE) ? 2 : 1;
  return r;
}

/* Is a name an element of list or Hash n gives a block one no literal spells? idx is the block parameter's place in
   the element: -1 the element itself, 0 a Hash's key or a pair's first, 1 the value or the second. */
static int iter_hands_computed(VoWalk *w, Compiler *c, int n, int idx, int depth) {
  const NodeTable *nt = c->nt;
  n = n >= 0 ? an_paren_tail(nt, n) : -1;
  if (n < 0 || depth > 10) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ArrayNode) {
    int en = 0; const int *ev = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++) {
      int e = ev[i];
      if (nt_kind(nt, e) == NK_SplatNode) {
        if (iter_hands_computed(w, c, nt_ref(nt, e, "expression"), idx, depth + 1)) return 1;
        continue;
      }
      if (nt_kind(nt, e) == NK_ArrayNode) {
        int pn = 0; const int *pv = nt_arr(nt, e, "elements", &pn);
        if (idx < 0 || idx >= pn) continue;
        e = pv[idx];
      }
      else if (idx > 0) continue;
      if (vo_walk_node(w, e, depth + 1)) return 1;
    }
    return 0;
  }
  if (k == NK_HashNode) {
    int en = 0; const int *ev = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en && idx >= 0; i++) {
      if (nt_kind(nt, ev[i]) == NK_AssocNode && idx < 2 &&
          vo_walk_node(w, nt_ref(nt, ev[i], idx ? "value" : "key"), depth + 1)) return 1;
      if (nt_kind(nt, ev[i]) == NK_AssocSplatNode &&
          iter_hands_computed(w, c, nt_ref(nt, ev[i], "value"), idx, depth + 1)) return 1;
    }
    return 0;
  }
  if (node_is_env(nt, n) || (idx <= 0 && list_names_from_outside(c, n, 0))) return 1;
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver"), an = 0, blk = nt_ref(nt, n, "block");
    const int *av = nt_call_args(nt, n, &an);
    if (!cn) return 0;
    if (call_may_run_def(c, n, cn)) {
      if (!ino_enter_defs(cn, idx, depth)) return 0;
      NT_FOREACH_KIND(nt, NK_DefNode, d)
        if (name_eq(nt, d, cn) && iter_hands_computed(w, c, body_tail_value(nt, d), idx, depth + 2)) return 1;
      return 0;
    }
    if (r < 0) return 0;
    int maps = sp_streq(cn, "map") || sp_streq(cn, "collect") || sp_streq(cn, "filter_map") || sp_streq(cn, "flat_map") ||
               sp_streq(cn, "to_h");
    int keys = sp_streq(cn, "transform_keys"), vals = sp_streq(cn, "transform_values");
    if (blk >= 0 && (maps || (keys && idx == 0) || (vals && idx == 1))) {
      if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
        int e = nt_ref(nt, blk, "expression");
        const char *sn = e >= 0 && nt_kind(nt, e) == NK_SymbolNode ? nt_str(nt, e, "value") : NULL;
        return sn && (!name_call_keeps_spelling(sn) || iter_hands_computed(w, c, r, idx, depth + 1));
      }
      int t = body_tail_value(nt, blk);
      if (t >= 0 && nt_kind(nt, t) == NK_ArrayNode && !keys && !vals) {
        int pn = 0; const int *pv = nt_arr(nt, t, "elements", &pn);
        if (sp_streq(cn, "flat_map")) return iter_hands_computed(w, c, t, idx, depth + 1);
        if (idx < 0 || idx >= pn) return 0;
        t = an_paren_tail(nt, pv[idx]);
      }
      else if (!keys && !vals && idx > 0) return 0;
      /* (`map { |x| x.to_sym }`: the names the block was handed) */
      while (t >= 0 && nt_kind(nt, t) == NK_CallNode && nt_ref(nt, t, "receiver") >= 0 && nt_str(nt, t, "name") &&
             name_call_keeps_spelling(nt_str(nt, t, "name")))
        t = an_paren_tail(nt, nt_ref(nt, t, "receiver"));
      return t >= 0 && vo_walk_node(w, t, depth + 1);
    }
    if (sp_streq(cn, "keys")) return iter_hands_computed(w, c, r, 0, depth + 1);
    if (sp_streq(cn, "values")) return iter_hands_computed(w, c, r, 1, depth + 1);
    if (sp_streq(cn, "zip")) return idx <= 0 ? iter_hands_computed(w, c, r, -1, depth + 1)
                                             : idx <= an && iter_hands_computed(w, c, av[idx - 1], -1, depth + 1);
    if (!maps && !keys && !vals && !list_call_keeps_names(cn)) return 0;
    if (iter_hands_computed(w, c, r, idx, depth + 1)) return 1;
    if (sp_streq(cn, "+") || sp_streq(cn, "|") || sp_streq(cn, "concat"))
      for (int i = 0; i < an; i++) if (iter_hands_computed(w, c, av[i], idx, depth + 1)) return 1;
    return 0;
  }
  if ((!nt_is_const_ref_kind(k) && !nt_is_lvar_or_ivar_read_kind(k)) || !nt_str(nt, n, "name") || !ino_enter(c, n, idx, depth)) return 0;
  if (k == NK_LocalVariableReadNode) {
    for (int x = an_local_writes_named_first(c, nt_str(nt, n, "name")); x >= 0; x = an_local_writes_named_next(x))
      if (container_same(c, n, x) && iter_hands_computed(w, c, nt_ref(nt, x, "value"), idx, depth + 1)) return 1;
  }
  else {
    int nw = 0;
    const int *ws = nt_nodes_of_kind(nt, k == NK_InstanceVariableReadNode ? NK_InstanceVariableWriteNode : NK_ConstantWriteNode, &nw);
    for (int i = 0; i < nw; i++)
      if (container_same(c, n, ws[i]) && iter_hands_computed(w, c, nt_ref(nt, ws[i], "value"), idx, depth + 1)) return 1;
  }
  /* what is stored into it: `names << "#{x}="`, `h["#{k}="] = v` */
  static const char *const stores[] = { "[]=", "store", "<<", "push", "append", "unshift", "prepend" };
  for (int si = 0; si < 7; si++)
    for (int s = an_calls_named_first(c, stores[si]); s >= 0; s = an_calls_named_next(s)) {
      if (nt_kind(nt, s) != NK_CallNode || !name_eq(nt, s, stores[si])) continue;
      int r = nt_ref(nt, s, "receiver"), an = 0;
      if (r < 0 || !container_same(c, n, r)) continue;
      const int *av = nt_call_args(nt, s, &an);
      if (si < 2) {
        /* (`names[0] = "#{x}="`: an Array's element is the value stored) */
        if ((an == 2 || (an > 2 && idx < 0)) && idx < 2 && vo_walk_node(w, av[idx < 0 ? an - 1 : idx], depth + 1)) return 1;
        continue;
      }
      for (int i = 0; i < an; i++) {
        int e = av[i];
        if (nt_kind(nt, e) == NK_ArrayNode) {
          int pn = 0; const int *pv = nt_arr(nt, e, "elements", &pn);
          if (idx < 0 || idx >= pn) continue;
          e = pv[idx];
        }
        else if (idx > 0 || nt_is_nonpos_arg_kind(nt_kind(nt, e))) continue;
        if (vo_walk_node(w, e, depth + 1)) return 1;
      }
    }
  return 0;
}
/* Block parameter vn's place among the parameters of block blk: *idx 0 on, *sub its place inside a `(a, b)` or -1,
   *of the number of parameters. 0 when the block does not bind it. */
static int block_binds_at(Compiler *c, int blk, const char *vn, int *idx, int *sub, int *of) {
  const NodeTable *nt = c->nt;
  int p = nt_ref(nt, blk, "parameters");
  *sub = -1;
  if (p < 0) return 0;
  NodeKind pk = nt_kind(nt, p);
  if (pk == NK_NumberedParametersNode) {
    *of = (int)nt_int(nt, p, "maximum", 1);
    for (int i = 0; i < 9; i++) {
      const char *pn = numbered_param_name(c, p, i);
      if (pn && sp_streq(pn, vn)) { *idx = i; return 1; }
    }
    return 0;
  }
  if (pk == NK_ItParametersNode) { *idx = 0; *of = 1; return sp_streq(vn, "it"); }
  if (pk == NK_BlockParametersNode) p = nt_ref(nt, p, "parameters");
  if (p < 0) return 0;
  int rn = 0, on = 0; const int *rq = nt_arr(nt, p, "requireds", &rn);
  nt_arr(nt, p, "optionals", &on);
  *of = rn + on + (nt_ref(nt, p, "rest") >= 0);
  for (int i = 0; i < rn; i++) {
    if (name_eq(nt, rq[i], vn)) { *idx = i; return 1; }
    if (nt_kind(nt, rq[i]) != NK_MultiTargetNode) continue;
    int ln = 0; const int *lv = nt_arr(nt, rq[i], "lefts", &ln);
    for (int j = 0; j < ln; j++) if (name_eq(nt, lv[j], vn)) { *idx = i; *sub = j; return 1; }
  }
  return 0;
}
/* Is block parameter `vn`, read at `arg`, handed a name no literal spells? `names.each { |m| o.send(m) }` with names
   built by a map, cut out of a String, or listed by `methods` reaches methods the send's literals do not name, as a
   method's parameter handed such a name does (param_handed_computed_name). A block of a program's own iterator, and
   what this walk does not know, answer 0: the literals. */
static int block_param_handed_computed_name(VoWalk *w, Compiler *c, int arg, const char *vn, int depth) {
  static const char *const ELEM[] = {
    "each", "each_pair", "each_entry", "reverse_each", "map", "collect", "flat_map", "filter_map", "select", "filter",
    "reject", "find", "detect", "find_all", "any?", "all?", "none?", "sum", "count", "to_h", "each_with_index",
    "with_index", "each_with_object", "with_object", "partition", "group_by", "sort_by", "min_by", "max_by",
    "take_while", "drop_while", "uniq", "to_set", "cycle", "delete_if", "keep_if", NULL };
  static const char *const PIECE[] = { "each_line", "each_char", "foreach", "gsub", "gsub!", "sub", "sub!", NULL };
  static const char *const SELF[] = { "tap", "then", "yield_self", NULL };
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par || depth > 10 || c->send_slices_read == 1) return 0;   /* (list_hands_outside_name) */
  int idx = 0, sub = -1, of = 0, call = -1;
  for (int p = par[arg]; p >= 0 && nt_kind(nt, p) != NK_DefNode; p = par[p]) {
    if (nt_kind(nt, p) != NK_BlockNode || !block_binds_at(c, p, vn, &idx, &sub, &of)) continue;
    call = par[p];
    break;
  }
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
  const char *cn = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver");
  if (!cn || r < 0 || call_may_run_def(c, call, cn)) return 0;
  if (sp_streq(cn, "scan")) return 1;
  if (str_in(cn, PIECE)) return idx == 0;
  if (str_in(cn, SELF)) return idx == 0 && vo_walk_node(w, r, depth + 1);
  int at;
  if (sp_streq(cn, "each_key")) at = 0;
  else if (sp_streq(cn, "each_value")) at = 1;
  else if (sp_streq(cn, "inject") || sp_streq(cn, "reduce")) { if (idx != 1) return 0; at = sub; }
  else if (!str_in(cn, ELEM)) return 0;
  else if (strstr(cn, "with_")) { if (idx != 0) return 0; at = sub; }
  else at = sub >= 0 ? sub : of > 1 ? idx : -1;
  int open = g_ino_open++;
  int res = iter_hands_computed(w, c, r, at, depth + 1);
  g_ino_open = open;
  if (!open) ino_close();
  return res;
}
/* Is local `vn`, read at `arg`, bound by a multiple assignment, a for loop or a pattern that hands it a name no
   literal spells (`cmd, arg = ARGV`, `cmd, *rest = line.split`)? */
static int binding_hands_computed_name(VoWalk *w, Compiler *c, int arg, const char *vn, int depth) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par || depth > 10 || c->send_slices_read == 1) return 0;   /* (list_hands_outside_name) */
  Scope *s = comp_scope_of(c, arg);
  for (int t = s ? comp_lvw_first_sc(c, (int)(s - c->scopes), vn) : -1; t >= 0; t = comp_lvw_next_sc(c, t)) {
    if (nt_kind(nt, t) != NK_LocalVariableTargetNode || !name_eq(nt, t, vn) || comp_scope_of(c, t) != s) continue;
    int p = par[t];
    NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_DefNode;
    int list = -1;   /* what it is handed an element of */
    if (pk == NK_MultiWriteNode) {
      int ln = 0, rn = 0, at = -1;
      const int *lv = nt_arr(nt, p, "lefts", &ln), *rv = nt_arr(nt, p, "rights", &rn);
      int v = nt_ref(nt, p, "value");
      v = v >= 0 ? an_paren_tail(nt, v) : -1;
      for (int i = 0; i < ln && at < 0; i++) if (lv[i] == t) at = i;
      if (v >= 0 && at >= 0 && nt_kind(nt, v) == NK_ArrayNode) {
        int en = 0, splat = 0; const int *ev = nt_arr(nt, v, "elements", &en);
        for (int i = 0; i <= at && i < en; i++) splat |= nt_kind(nt, ev[i]) == NK_SplatNode;
        if (!splat) {
          if (at < en && vo_walk_node(w, ev[at], depth + 1)) return 1;
          continue;
        }
      }
      for (int i = 0; i < rn && at < 0; i++) if (rv[i] == t) at = i;
      if (at >= 0) list = v;
    }
    else if (pk == NK_ForNode) list = nt_ref(nt, p, "index") == t ? nt_ref(nt, p, "collection") : -1;   /* (`for cmd in ARGV`) */
    else {   /* (`case ARGV in [cmd, *rest]`) */
      while (p >= 0 && nt_kind(nt, p) != NK_CaseMatchNode && nt_kind(nt, p) != NK_MatchRequiredNode &&
             nt_kind(nt, p) != NK_MatchPredicateNode && nt_kind(nt, p) != NK_StatementsNode && nt_kind(nt, p) != NK_DefNode) p = par[p];
      pk = p >= 0 ? nt_kind(nt, p) : NK_DefNode;
      if (pk != NK_StatementsNode && pk != NK_DefNode &&
          list_hands_outside_name(c, nt_ref(nt, p, pk == NK_CaseMatchNode ? "predicate" : "value"))) return 1;
    }
    if (list < 0) continue;
    int open = g_ino_open++;
    int res = iter_hands_computed(w, c, list, -1, depth + 1);
    g_ino_open = open;
    if (!open) ino_close();
    if (res) return 1;
  }
  return 0;
}
/* The call whose literal block has vn, the name of local read `node` in it, as a required parameter (the pos-th of
   npos); -1 for none */
static int block_param_call(Compiler *c, int node, const char *vn, int *pos, int *npos) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int n = node, up; n >= 0 && (up = par[n]) >= 0; n = up) {
    if (nt_kind(nt, n) == NK_DefNode) return -1;
    if (nt_kind(nt, n) != NK_BlockNode) continue;
    int ps = nt_ref(nt, n, "parameters"), nr = 0;
    if (ps >= 0 && nt_kind(nt, ps) == NK_BlockParametersNode) ps = nt_ref(nt, ps, "parameters");
    const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &nr) : NULL;
    for (int i = 0; i < nr; i++)
      if (sp_streq(nt_str(nt, req[i], "name"), vn)) {
        *pos = i; *npos = nr;
        return nt_kind(nt, up) == NK_CallNode ? up : -1;
      }
  }
  return -1;
}
/* What a block takes of a list: its elements (a Hash's pairs whole), or a Hash's keys or values alone */
typedef enum { LS_ALL, LS_KEYS, LS_VALUES } ListSide;
static ANameHash g_lhb_seen;   /* the variables a question has walked already */
static int lhb_enter(NodeKind kind, int owner, const char *name, ListSide side) {
  char *k = g_crh_key(kind, name, owner, side);
  if (anh_has(&g_lhb_seen, k)) { free(k); return 0; }
  anh_add(&g_lhb_seen, k);
  return 1;
}
static int block_list_side_holds_built(Compiler *c, int call, int pos, int npos, int depth);
static int list_holds_built(Compiler *c, int n, ListSide side, int depth);
/* Does variable or constant n hold a name no literal spells? */
static int list_var_built(Compiler *c, int n, int depth) {
  NodeKind k = n >= 0 ? nt_kind(c->nt, n) : NK_NONE;
  return (nt_is_lvar_or_ivar_read_kind(k) || nt_is_const_ref_kind(k)) && list_holds_built(c, n, LS_ALL, depth + 1);
}
/* Is element n of a list such a name: built where it is written, or what a variable holds? */
static int list_elem_built(Compiler *c, int n, int depth) {
  return subtree_builds_name_at(c->nt, n, 0, CONV_VALUE) || list_var_built(c, n, depth);
}
/* Does the block b of a map (to_h: of its pairs, a side of them) answer such a variable? */
static int map_block_var_built(Compiler *c, int b, int to_h, ListSide side, int depth) {
  const NodeTable *nt = c->nt;
  int n = 0, body = nt_ref(nt, b, "body");
  const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  int t = st && n > 0 ? st[n - 1] : -1;
  if (t < 0 || nt_kind(nt, t) != NK_ArrayNode) return list_var_built(c, t, depth);
  const int *el = nt_arr(nt, t, "elements", &n);
  for (int i = 0; i < n; i++)
    if (!(to_h && side != LS_ALL && (i == 0) != (side == LS_KEYS)) && list_var_built(c, el[i], depth)) return 1;
  return 0;
}
/* A node that reads or writes a local (1) or an instance variable (2) */
static int list_var_kind(NodeKind k) {
  switch (k) {
  case NK_LocalVariableReadNode: case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode:
  case NK_LocalVariableAndWriteNode: case NK_LocalVariableOperatorWriteNode: return 1;
  case NK_InstanceVariableReadNode: case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableOperatorWriteNode: return 2;
  default: return 0;
  }
}
/* Do nodes r and x name one variable (container_same, for a `(names ||= [])` too)? */
static int list_same(Compiler *c, int r, int x) {
  int v = list_var_kind(nt_kind(c->nt, r));
  if (!v) return container_same(c, r, x);
  return list_var_kind(nt_kind(c->nt, x)) == v && sp_streq(nt_str(c->nt, r, "name"), nt_str(c->nt, x, "name")) &&
         (v == 1 ? comp_scope_of(c, x) == comp_scope_of(c, r) : comp_ivar_owner(c, x) == comp_ivar_owner(c, r));
}
/* ...as the elements a program stores into the list variable r names (`r[k] = v`, `r << v`) */
static int list_stores_built(Compiler *c, int r, ListSide side, int depth) {
  static const char *const stores[] = { "[]=", "store", "<<", "push", "append", "unshift", "prepend" };
  const NodeTable *nt = c->nt;
  for (size_t i = 0; i < sizeof stores / sizeof stores[0]; i++)
    for (int s = an_calls_named_first(c, stores[i]); s >= 0; s = an_calls_named_next(s)) {
      if (nt_kind(nt, s) != NK_CallNode || !sp_streq(nt_str(nt, s, "name"), stores[i])) continue;
      int wr = nt_ref(nt, s, "receiver"), an = 0;
      if (wr < 0 || !list_same(c, r, wr)) continue;
      const int *av = nt_call_args(nt, s, &an);
      for (int a = 0; a < an; a++) {
        if (i < 2 && an == 2 && side != LS_ALL && (a == 0) != (side == LS_KEYS)) continue;
        if (list_elem_built(c, av[a], depth)) return 1;
      }
    }
  return 0;
}
/* ...as what a `||=`, `&&=` or `+=` of the local or instance variable r names stores */
static int list_op_writes_hold_built(Compiler *c, int r, ListSide side, int depth) {
  static const NodeKind lk[] = { NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode, NK_LocalVariableOperatorWriteNode };
  static const NodeKind ik[] = { NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode };
  const NodeTable *nt = c->nt;
  int local = list_var_kind(nt_kind(nt, r)) == 1;
  for (int q = 0; q < 3; q++) {
    int nw = 0;
    const int *ws = nt_nodes_of_kind(nt, local ? lk[q] : ik[q], &nw);
    for (int i = 0; i < nw; i++)
      if (list_same(c, r, ws[i]) && list_holds_built(c, nt_ref(nt, ws[i], "value"), side, depth + 1)) return 1;
  }
  return 0;
}
/* ...as the lists the callers of its method hand parameter r, or its default */
static int list_param_holds_built(Compiler *c, int r, ListSide side, int depth) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, r, "name");
  Scope *sc = comp_scope_of(c, r);
  LocalVar *lv = sc && sc->name && sc->def_node >= 0 ? scope_local(sc, vn) : NULL;
  if (!lv || !lv->is_param) return 0;
  int pi = -1;
  for (int k = 0; k < sc->nparams && pi < 0; k++) if (sc->pnames[k] && sp_streq(sc->pnames[k], vn)) pi = k;
  int rest = pi >= 0 && pi == sc->rest_idx;
  if (pi < 0 || (!rest && sc->rest_idx >= 0 && pi > sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx)) return 0;
  if (!rest && list_holds_built(c, sc->pdefault[pi], side, depth + 1)) return 1;
  const char *cn = sp_streq(sc->name, "initialize") ? "new" : sc->name;
  for (int id = an_calls_named_first(c, cn); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode || !sp_streq(nt_str(nt, id, "name"), cn)) continue;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    if (pi >= an || nt_argv_has_splat(nt, av, pi)) continue;
    for (int a = pi; rest && a < an; a++)   /* (`*names`: the arguments are its elements) */
      if (nt_kind(nt, av[a]) == NK_SplatNode ? list_holds_built(c, nt_ref(nt, av[a], "expression"), LS_ALL, depth + 1)
                                             : list_elem_built(c, av[a], depth)) return 1;
    if (rest) continue;
    NodeKind ak = nt_kind(nt, av[pi]);
    if (nt_is_nonpos_arg_kind(ak) && ak != NK_KeywordHashNode) continue;   /* (`go(a: 1)` hands a Hash) */
    if (list_holds_built(c, av[pi], side, depth + 1)) return 1;
  }
  return 0;
}
/* Is list n (its side) seen to hold a name no literal spells: written in its literal, by the block of a map in its
   chain, or by a store? A list that comes from where this does not look is taken to hold names the program spells, as
   the element of an unknown container is: the call that made it (`[:a].freeze`, `Hooks.names`) tells nothing. */
static int list_holds_built(Compiler *c, int n, ListSide side, int depth) {
  static const char *const maps[] = { "map", "collect", "flat_map", "collect_concat", "filter_map", "to_h", NULL };
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  if (depth > 400) return 1;   /* (each variable is walked once: this bounds the stack alone. Computed is the safe answer) */
  NodeKind k = nt_kind(nt, n);
  const char *nm = nt_str(nt, n, "name");
  int en = 0;
  switch (k) {
  case NK_ParenthesesNode: {
    int t = an_paren_tail(nt, n);
    return t >= 0 && t != n && list_holds_built(c, t, side, depth + 1);
  }
  case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode:   /* (the text a `split` cuts, the name a variable holds) */
    return 1;
  case NK_StatementsNode: {
    const int *b = nt_arr(nt, n, "body", &en);
    return en > 0 && list_holds_built(c, b[en - 1], side, depth + 1);
  }
  case NK_IfNode: case NK_UnlessNode: case NK_ElseNode:
    return list_holds_built(c, nt_ref(nt, n, "statements"), side, depth + 1) ||
           (k != NK_ElseNode && list_holds_built(c, nt_ref(nt, n, k == NK_IfNode ? "subsequent" : "else_clause"), side, depth + 1));
  case NK_OrNode: case NK_AndNode:
    return list_holds_built(c, nt_ref(nt, n, "left"), side, depth + 1) || list_holds_built(c, nt_ref(nt, n, "right"), side, depth + 1);
  case NK_ArrayNode: {
    const int *el = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++)
      if (nt_kind(nt, el[i]) == NK_SplatNode ? list_holds_built(c, nt_ref(nt, el[i], "expression"), LS_ALL, depth + 1)
                                             : list_elem_built(c, el[i], depth)) return 1;
    return 0;
  }
  case NK_HashNode: case NK_KeywordHashNode: {
    const int *el = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++) {
      if (nt_kind(nt, el[i]) != NK_AssocNode) {
        if (list_holds_built(c, nt_ref(nt, el[i], "value"), side, depth + 1)) return 1;
        continue;
      }
      if (side != LS_VALUES && list_elem_built(c, nt_ref(nt, el[i], "key"), depth)) return 1;
      if (side != LS_KEYS && list_elem_built(c, nt_ref(nt, el[i], "value"), depth)) return 1;
    }
    return 0;
  }
  case NK_ConstantReadNode: case NK_ConstantPathNode: {
    if (!nm || !lhb_enter(NK_ConstantReadNode, -1, nm, side)) return 0;
    const ConstTableWrites *ctw = const_table_writes_of(c);
    int ck = anh_find(&ctw->names, nm);
    if (ck >= 0 && (ctw->sole_w[ck] >= 0 ? list_holds_built(c, nt_ref(nt, ctw->sole_w[ck], "value"), side, depth + 1)
                                         : ctw->builds[ck])) return 1;
    return list_stores_built(c, n, side, depth);
  }
  case NK_InstanceVariableReadNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
  case NK_InstanceVariableOperatorWriteNode: {   /* (`(@names ||= [...]).each`) */
    if (!nm || !lhb_enter(NK_InstanceVariableReadNode, comp_ivar_owner(c, n), nm, side)) return 0;
    int nw = 0;
    const int *ws = nt_nodes_of_kind(nt, NK_InstanceVariableWriteNode, &nw);
    for (int i = 0; i < nw; i++)
      if (list_same(c, n, ws[i]) && list_holds_built(c, nt_ref(nt, ws[i], "value"), side, depth + 1)) return 1;
    return list_op_writes_hold_built(c, n, side, depth) || list_stores_built(c, n, side, depth);
  }
  case NK_LocalVariableReadNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
  case NK_LocalVariableOperatorWriteNode: {
    Scope *sc = nm ? comp_scope_of(c, n) : NULL;
    if (!sc || !lhb_enter(NK_LocalVariableReadNode, (int)(sc - c->scopes), nm, side)) return 0;
    int wrote = 0;
    for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !list_same(c, n, w)) continue;
      wrote = 1;
      if (list_holds_built(c, nt_ref(nt, w, "value"), side, depth + 1)) return 1;
    }
    if (list_op_writes_hold_built(c, n, side, depth) || list_stores_built(c, n, side, depth)) return 1;
    int pos = 0, npos = 0, site = wrote ? -1 : block_param_call(c, n, nm, &pos, &npos);
    if (site >= 0) return block_list_side_holds_built(c, site, pos, npos, depth + 1);   /* (a list of lists) */
    return list_param_holds_built(c, n, side, depth);
  }
  case NK_CallNode: {
    int r = nt_ref(nt, n, "receiver"), b = nt_ref(nt, n, "block"), an = 0;
    if (r < 0 || !nm) return 0;
    if (node_builds_name_at(nt, n, CONV_VALUE)) return 1;   /* (the name a variable among a list's elements holds) */
    if (b >= 0 && nt_kind(nt, b) == NK_BlockNode && str_in(nm, maps) &&
        (subtree_builds_name_at(nt, b, 0, CONV_CALL) || map_block_var_built(c, b, sp_streq(nm, "to_h"), side, depth))) return 1;
    const int *av = nt_call_args(nt, n, &an);
    if (an == 1 && (sp_streq(nm, "+") || sp_streq(nm, "|")) && list_holds_built(c, av[0], side, depth + 1)) return 1;
    if (sp_streq(nm, "keys")) side = LS_KEYS;
    else if (sp_streq(nm, "values")) side = LS_VALUES;
    else if (sp_streq(nm, "invert")) side = side == LS_KEYS ? LS_VALUES : side == LS_VALUES ? LS_KEYS : LS_ALL;
    return list_holds_built(c, r, side, depth + 1);
  }
  default:
    /* (`(names = [...]).each`) */
    return nt_is_write_kind(k) && list_holds_built(c, nt_ref(nt, n, "value"), side, depth + 1);
  }
}
/* Is the pos-th of the npos values call hands its block out of a list seen to hold built names? */
static int block_list_side_holds_built(Compiler *c, int call, int pos, int npos, int depth) {
  static const char *const pairs[] = { "each", "each_pair", "map", "collect", "flat_map", "filter_map", "select", "filter",
                                       "reject", "find", "detect", "find_all", "partition", "any?", "all?", "none?", "count",
                                       "sum", "to_h", "sort_by", "min_by", "max_by", "group_by", "delete_if", "keep_if", NULL };
  const char *nm = nt_str(c->nt, call, "name");
  if (!nm) return 0;
  if (pos > 0 && (sp_streq(nm, "each_with_index") || sp_streq(nm, "with_index"))) return 0;
  /* (an iterator of the program's own may hand its block's two parameters anything) */
  ListSide side = sp_streq(nm, "each_key") ? LS_KEYS : sp_streq(nm, "each_value") ? LS_VALUES
                : npos != 2 || !str_in(nm, pairs) ? LS_ALL : pos == 0 ? LS_KEYS : LS_VALUES;
  return list_holds_built(c, nt_ref(c->nt, call, "receiver"), side, depth);
}
static int block_list_holds_built(Compiler *c, int call, int pos, int npos) {
  anh_free_owned(&g_lhb_seen);
  int res = block_list_side_holds_built(c, call, pos, npos, 0);
  anh_free_owned(&g_lhb_seen);
  return res;
}
static VoAction send_name_is_computed_node(VoWalk *w, int node, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  /* an instance variable holds what its writes store (`@name = name` in
     initialize, then `send(@name)`, #12025): one that stores a computed
     name, or a variable handed one, holds a name no literal spells */
  if (k == NK_InstanceVariableReadNode || k == NK_InstanceVariableOrWriteNode ||
      k == NK_InstanceVariableAndWriteNode) {
    if (k != NK_InstanceVariableReadNode &&
        vo_walk_node(w, nt_ref(nt, node, "value"), depth)) return VO_STOP_1;
    const char *iv = nt_str(nt, node, "name");
    if (!iv) return VO_STOP_0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_slot(VOK_IVAR, 0, iv), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int nw = 0, res = 0;
    const int *ws = nt_nodes_of_kind(nt, NK_InstanceVariableWriteNode, &nw);
    for (int i = 0; i < nw && !res; i++) {
      const char *wn = nt_str(nt, ws[i], "name");
      if (!wn || !sp_streq(wn, iv)) continue;
      if (vo_walk_node(w, nt_ref(nt, ws[i], "value"), depth + 1)) res = 1;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, res) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_ItLocalVariableReadNode)
    return block_param_handed_computed_name(w, c, node, "it", depth) ? VO_STOP_1 : VO_STOP_0;
  if (k == NK_LocalVariableReadNode || k == NK_LocalVariableOrWriteNode ||
      k == NK_LocalVariableAndWriteNode) {
    if (k != NK_LocalVariableReadNode &&
        vo_walk_node(w, nt_ref(nt, node, "value"), depth)) return VO_STOP_1;
    const char *vn = nt_str(nt, node, "name");
    Scope *sc = vn ? comp_scope_of(c, node) : NULL;
    if (!vn || !sc) return VO_STOP_0;
    int si = (int)(sc - c->scopes);
    int first_w = -1;
    for (int id = comp_lvw_first_sc(c, si, vn); id >= 0; id = comp_lvw_next_sc(c, id)) {
      if (nt_kind(nt, id) != NK_LocalVariableWriteNode || comp_scope_of(c, id) != sc) continue;
      if (nt_int(nt, id, "feat_ck_conv", 0)) continue;
      const char *wn = nt_str(nt, id, "name");
      if (wn && sp_streq(wn, vn)) { first_w = id; break; }
    }
    if (binding_hands_computed_name(w, c, node, vn, depth)) return VO_STOP_1;
    /* a parameter no statement of the method rebinds: the names its callers hand it, or a block's: its iterator */
    if (first_w < 0) {
      int pos = 0, npos = 0, site = block_param_call(c, node, vn, &pos, &npos);
      /* (an element of the list: where the receiver has no arms for a computed name, it is read as one the program
         spells, dsend_slice_as_element) */
      if (site >= 0 && !c->send_lists_read && block_list_holds_built(c, site, pos, npos)) return VO_STOP_1;
      return (site < 0 && param_handed_computed_name(w, c, node, vn, depth)) ||
             block_param_handed_computed_name(w, c, node, vn, depth) ? VO_STOP_1 : VO_STOP_0;
    }
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(si, vn), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int res = 0;
    for (int id = first_w; id >= 0 && !res; id = comp_lvw_next_sc(c, id)) {
      if (nt_kind(nt, id) != NK_LocalVariableWriteNode || comp_scope_of(c, id) != sc) continue;
      if (nt_int(nt, id, "feat_ck_conv", 0)) continue;
      const char *wn = nt_str(nt, id, "name");
      if (!wn || !sp_streq(wn, vn)) continue;
      /* a local bound to an element (`step = PLAN[i]; send(step)`) or another
         local (`t = s`, as `&s` binds the Symbol it is passed) is that value */
      if (vo_walk_node(w, nt_ref(nt, id, "value"), depth + 1)) res = 1;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, res) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_CallOrWriteNode || k == NK_CallAndWriteNode ||
      k == NK_IndexOrWriteNode || k == NK_IndexAndWriteNode)
    return VO_STOP_1;
  if (nt_is_write_kind(k) && !nt_is_op_write_kind(k) && k != NK_MatchWriteNode)
    return vo_walk_node(w, nt_ref(nt, node, "value"), depth) ? VO_STOP_1 : VO_STOP_0;
  /* (`$1`, `$&`: text a match cut out) */
  if (k == NK_NumberedReferenceReadNode || k == NK_BackReferenceReadNode)
    return c->send_slices_read ? VO_STOP_0 : VO_STOP_1;
  if (node_is_container_read(nt, node))
    return container_read_holds_computed(c, node) ? VO_STOP_1 : VO_STOP_0;
  if (node_builds_unnamed_object(c, node))
    return VO_STOP_0;
  if (node_is_computed_name(nt, node))
    return VO_STOP_1;
  return VO_CONT;
}

/* Is read id of an Array one that leaves it as it is and gives it to no one: `*args`, `args[0]`, `args.drop(1)`...?
   (Not by a method of that name the program gives Array.) */
static int rest_read_keeps(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  static const char *const reads[] = { "[]", "first", "drop", "size", "length", "empty?" };
  int up = par[id];
  if (up < 0) return 0;
  if (nt_kind(nt, up) == NK_SplatNode) return 1;
  const char *nm = nt_kind(nt, up) == NK_CallNode && nt_ref(nt, up, "receiver") == id ? nt_str(nt, up, "name") : NULL;
  int own = comp_core_class(c, CORE_ARRAY);
  for (size_t i = 0; nm && i < sizeof reads / sizeof reads[0]; i++)
    if (sp_streq(nm, reads[i])) return own < 0 || call_target(c, -1, own, nm, CT_REACH, NULL) < 0;
  return 0;
}
/* May code that names no local reach those of scope sc: a `binding` or an eval in it, or the binding of a block of its? */
static int scope_locals_open(Compiler *c, const Scope *sc) {
  static const char *const names[] = { "binding", "eval", "instance_eval", "class_eval", "module_eval" };
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    for (int id = an_calls_named_first(c, names[i]); id >= 0; id = an_calls_named_next(id))
      if (comp_scope_of(c, id) == sc || (i == 0 && nt_ref(c->nt, id, "receiver") >= 0)) return 1;
  return 0;
}
/* The local whose first element arg, a send's first argument, hands on: `*args`, `args[0]`, `args.first`; -1 for none */
static int rest_first_read(const NodeTable *nt, int arg) {
  int r = -1, n = 0;
  if (nt_kind(nt, arg) == NK_SplatNode) r = nt_ref(nt, arg, "expression");
  else if (nt_kind(nt, arg) == NK_CallNode && nt_ref(nt, arg, "block") < 0) {
    const int *av = nt_call_args(nt, arg, &n);
    const char *nm = nt_str(nt, arg, "name");
    if ((n == 0 && sp_streq(nm, "first")) ||
        (n == 1 && sp_streq(nm, "[]") && nt_kind(nt, av[0]) == NK_IntegerNode && nt_int(nt, av[0], "value", -1) == 0))
      r = nt_ref(nt, arg, "receiver");
  }
  return r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? r : -1;
}
int an_scope_is_mm(Compiler *c, const Scope *sc) {
  if (!sc || !sc->name || strncmp(sc->name, "method_missing", 14)) return 0;
  const char *copy = sc->name + 14;
  if (!*copy) return 1;
  /* (an arm's def has the name it was written with, "cond_base") */
  const char *base = sc->def_node >= 0 ? nt_str(c->nt, sc->def_node, "cond_base") : NULL;
  return sp_streq(copy, "#pf") || (*copy == '#' && base && sp_streq(base, "method_missing"));
}
/* Is node v the name method_missing, or a copy's, which an alias of a conditional one was given? */
static int mm_name_node(const NodeTable *nt, int v) {
  const char *n = an_literal_name(nt, v);
  return n && !strncmp(n, "method_missing", 14) && (!n[14] || n[14] == '#');
}
/* Does an alias give a method_missing another name, which a call hands any name (`alias relay method_missing`)? */
static int mm_aliased(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (c->mm_alias_made) return 1;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id)
    if (mm_name_node(nt, nt_ref(nt, id, "old_name"))) return 1;
  for (int id = an_calls_named_first(c, "alias_method"); id >= 0; id = an_calls_named_next(id)) {
    int n = 0;
    const int *av = nt_call_args(nt, id, &n);
    if (n == 2 && mm_name_node(nt, av[1])) return 1;
  }
  return 0;
}
int an_scope_dispatches_mm(Compiler *c, const Scope *sc) {
  return an_scope_is_mm(c, sc) && sc->def_node >= 0 && nt_pass_flag(c->nt, sc->def_node, NT_PF_COND_DISPATCH) &&
         !mm_aliased(c);
}
/* See analyze.h */
static int missing_name_param_of(Compiler *c, int arg, int pf) {
  const NodeTable *nt = c->nt;
  int rest = arg >= 0 && arg < nt->count ? rest_first_read(nt, arg) : -1;
  if (rest >= 0) arg = rest;
  if (arg < 0 || arg >= nt->count || nt_kind(nt, arg) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, arg, "name");
  Scope *sc = vn ? comp_scope_of(c, arg) : NULL;
  if (!sc || !sc->name || sc->def_node < 0 || sc->is_cmethod ||
      !(pf ? an_scope_is_mm(c, sc) : sp_streq(sc->name, "method_missing")))
    return 0;
  int pn = nt_ref(nt, sc->def_node, "parameters"), nreq = 0;
  const int *req = pn >= 0 ? nt_arr(nt, pn, "requireds", &nreq) : NULL;
  int p = nreq > 0 ? req[0] : -1;
  if (rest >= 0) {   /* (`method_missing(*args)`: the name is the first of the rest, where no other parameter takes it) */
    int no = 0, np = 0;
    p = pn >= 0 ? nt_ref(nt, pn, "rest") : -1;
    if (pn >= 0) { nt_arr(nt, pn, "optionals", &no); nt_arr(nt, pn, "posts", &np); }
    if (nreq || no || np || p < 0 || nt_kind(nt, p) != NK_RestParameterNode || scope_locals_open(c, sc)) return 0;
    const int *par = comp_parent_map(c);
    NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, id)
      if (sp_streq(nt_str(nt, id, "name"), vn) && comp_scope_of(c, id) == sc && !rest_read_keeps(c, par, id)) return 0;
  }
  if (p < 0) return 0;
  const char *p0 = nt_str(nt, p, "name");
  if (!p0 || !sp_streq(p0, vn)) return 0;
  /* no write of it, and no parameter of a block in the method takes its name */
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, vn) && comp_scope_of(c, w) == sc) return 0;
  }
  for (int id = sc->def_node; id < nt->count; id++) {
    if (id == p || !nt_is_param_kind(nt_kind(nt, id))) continue;
    const char *n2 = nt_str(nt, id, "name");
    if (n2 && sp_streq(n2, vn) && comp_scope_of(c, id) == sc) return 0;
  }
  return !mm_aliased(c);
}

int an_missing_name_param(Compiler *c, int arg) { return missing_name_param_of(c, arg, 0); }
int an_missing_name_param_any(Compiler *c, int arg) { return missing_name_param_of(c, arg, 1); }

int an_send_name_is_computed(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  if (arg < 0 || arg >= nt->count) return 0;
  /* O(1) fast path for leaf literals and direct calls: desugar_dynamic_send
     queries every CallNode's first argument across the program. */
  switch (nt_kind(nt, arg)) {
  case NK_IntegerNode: case NK_FloatNode: case NK_SymbolNode: case NK_StringNode:
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_SelfNode:
  case NK_ArrayNode: case NK_HashNode: case NK_RangeNode:
  case NK_ConstantReadNode: case NK_ConstantPathNode:
    return 0;
  case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode:
    return 1;
  case NK_NumberedReferenceReadNode: case NK_BackReferenceReadNode:
    return !c->send_slices_read;
  case NK_CallNode:
    if (node_is_container_read(nt, arg)) return container_read_holds_computed(c, arg);
    if (node_builds_unnamed_object(c, arg)) return 0;
    return 1;
  case NK_LocalVariableReadNode: {
    /* the Symbol a `to_proc` split holds (sym_to_proc_poly_split), where only
       the program's literals reach it: one of those, as a local's literal is */
    const char *vn = nt_str(nt, arg, "name");
    /* the Symbol a poly `&sym` made at run time binds (the syms.dyn arm of
       the block-argument split, `__psyt_N`, also as a block's capture of it):
       computed, whatever literal the rest of the value may be */
    if (vn && (strncmp(vn, "__psyt_", 7) == 0 || (strncmp(vn, "__cap_", 6) == 0 && strstr(vn, "___psyt_")))) return 1;
    if (vn && strncmp(vn, "__svq_", 6) == 0) {
      int any = 0, lit = 1;
      for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
        const char *wn = nt_str(nt, w, "name");
        if (!wn || !sp_streq(wn, vn)) continue;
        any = 1;
        if (!nt_int(nt, w, "svq_literal_names", 0)) lit = 0;
      }
      if (any && lit) return 0;
    }
    break;
  }
  default:
    break;
  }
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_BEGIN_BOTH,
    .max_depth = 12,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = send_name_is_computed_node,
    .on_vp_special = vo_special_gave_up
  };
  unsigned held = c->send_name_waits_from;
  c->send_name_waits_from = c->send_name_waits;
  int r = vo_walk_run(c, &cfg, arg, c);
  c->send_name_waits_from = held;
  return r;
}
/* ...asked for the name of send `id`, which may be read as an element of a
   table (dsend_slice_as_element). */
int an_send_computes_name(Compiler *c, int id, int arg) {
  int held = c->send_slices_read, held_lists = c->send_lists_read;
  if (nt_int(c->nt, id, "dsend_slice_element", 0)) c->send_slices_read = c->send_lists_read = 1;
  int r = an_send_name_is_computed(c, arg);
  c->send_slices_read = held;
  c->send_lists_read = held_lists;
  return r;
}

/* Is file `fid` a bundled package's: one a require found among them, or one beside or below it that the package
   require_relatives? The parser names the first by its whole path, and the second from the current directory where the
   entry file is given relative to it (sp_shown_path): the answer is the same however the entry is named. */
int an_file_in_package(const NodeTable *nt, int fid) {
  int tier = nt_file_tier(nt, fid);
  if (tier != SP_LIB_NONE) return tier == SP_LIB_PACKAGE;
  const char *path = nt_file_path(nt, fid), *in;
  char cwd[1024];
  size_t cl = path && path[0] != '/' && getcwd(cwd, sizeof cwd) ? strlen(cwd) : 0;
  for (int p = 0; path && (in = nt_file_path(nt, p)); p++) {
    if (nt_file_tier(nt, p) != SP_LIB_PACKAGE) continue;
    /* (the last "packages/" that names the package's own directory: the root above may have one of the name) */
    const char *cut = NULL;
    for (const char *q = in; (q = strstr(q, "packages/")); q += 9) cut = q;
    const char *end = cut ? strchr(cut + 9, '/') : NULL;
    if (!end) continue;
    if (cl && strncmp(in, cwd, cl) == 0 && in[cl] == '/' && in + cl < end) in += cl + 1;
    if (strncmp(path, in, (size_t)(end - in + 1)) == 0) return 1;
  }
  return 0;
}

int an_indexed_each_source(const NodeTable *nt, int recv) {
  const char *rn = nt_str(nt, recv, "name");
  if (rn && sp_streq(rn, "each_with_index")) return nt_ref(nt, recv, "receiver");
  if (!rn || !sp_streq(rn, "with_index")) return -1;
  int wir = nt_ref(nt, recv, "receiver");
  if (wir >= 0 && nt_kind(nt, wir) == NK_CallNode &&
      nt_name_is(nt, wir, SYM_EACH) &&
      nt_ref(nt, wir, "block") < 0)
    return nt_ref(nt, wir, "receiver");
  return -1;
}

void an_node_dir(const NodeTable *nt, int id, char *dir, size_t cap) {
  const char *sf = nt_str(nt, id, "src_file");
  if (!sf) sf = nt->source_file;
  const char *sl = sf ? strrchr(sf, '/') : NULL;
  size_t n = sl && sl > sf ? (size_t)(sl - sf) : 1;
  if (n >= cap) n = cap - 1;
  memcpy(dir, sl ? sf : ".", n); dir[n] = 0;
  /* CRuby's __dir__ is the file's real directory, whatever path the compiler was given */
  char *real = realpath(dir, NULL);
  if (real && strlen(real) < cap) memcpy(dir, real, strlen(real) + 1);
  free(real);
}

/* The classes whose instances are the runtime's IO handles (sp_File). */
static const int io_family[] = {
  CORE_FILE, CORE_IO, CORE_TCPSERVER, CORE_TCPSOCKET, CORE_UDPSOCKET, CORE_IPSOCKET, CORE_UNIXSERVER,
  CORE_UNIXSOCKET, CORE_SOCKET, CORE_BASICSOCKET, -1 };
int io_family_name(const char *n) {
  if (!n) return 0;
  if (is_io_class_name(n)) return 1;
  /* a socket class is the builtin only once the program loads socket
     (asked after the name matches: it walks the program's requires) */
  for (int i = 2; io_family[i] >= 0; i++) if (sp_streq(n, core_class_name(io_family[i]))) return sp_feature_required("socket");
  return 0;
}
/* Class k is a reopening of one of them, not a class of that name nested
   in a module of the program's own. */
int io_family_class(Compiler *c, int k) {
  return k >= 0 && k < c->nclasses && c->classes[k].enclosing_class < 0 &&
         io_family_name(c->classes[k].name);
}
/* A typed IO's kind is only known at run time. Its reopened method is looked
   up as a File's first (File, then IO), then as a socket's. */
int io_reopen_class(Compiler *c, int id, const char *name) {
  if (!name || (id >= 0 && c->io_builtin_node == id)) return -1;
  for (int i = 0; io_family[i] >= 0; i++) {
    int k = comp_core_class(c, io_family[i]);
    MethodLookup ml = { .def_class = -1 };
    if (k >= 0 && call_target(c, id, k, name, 0, &ml) >= 0 && io_family_class(c, ml.def_class)) return ml.def_class;
  }
  return -1;
}
/* The IO-family reopenings (io_family_class) in class order, kept while the
   class count and shape hold: cplan_io_arms asked every class's name at
   each call it serves, a boxed call's visibility check among them, which a
   program of many classes paid at every site (#10546). */
const int *io_family_classes(Compiler *c, int *n) {
  AnUtilCaches *au = an_util_caches(c);
  if (au->iofc.nclasses != c->nclasses || au->iofc.shape != comp_class_shape_gen()) {
    free(au->iofc.ids);
    au->iofc.ids = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    au->iofc.n = 0;
    for (int k = 0; k < c->nclasses; k++) if (io_family_class(c, k)) au->iofc.ids[au->iofc.n++] = k;
    au->iofc.nclasses = c->nclasses; au->iofc.shape = comp_class_shape_gen();
  }
  *n = au->iofc.n;
  return au->iofc.ids;
}
/* The builtin superclass of an IO-family class, as lib/sp_io.c walks a
   handle's kind (sp_io_super_of); NULL above IO. */
const char *io_super_name(const char *k) {
  static const char *const pairs[][2] = {
    {"TCPServer", "TCPSocket"}, {"TCPSocket", "IPSocket"}, {"UDPSocket", "IPSocket"},
    {"IPSocket", "BasicSocket"}, {"UNIXServer", "UNIXSocket"}, {"UNIXSocket", "BasicSocket"},
    {"Socket", "BasicSocket"}, {"BasicSocket", "IO"}, {"File", "IO"}, {NULL, NULL} };
  for (int i = 0; pairs[i][0]; i++) if (sp_streq(k, pairs[i][0])) return pairs[i][1];
  return NULL;
}
/* Is IO-family class k the class `owner` or below it? */
int io_family_descends(Compiler *c, int k, int owner) {
  if (!io_family_class(c, k) || !io_family_class(c, owner)) return 0;
  for (const char *n = c->classes[k].name; n; n = io_super_name(n))
    if (sp_streq(n, c->classes[owner].name)) return 1;
  return 0;
}

/* Builtin classes that the builtin class table lacks: Monitor, and
   OpenStruct once `require "ostruct"` makes it one. */
int is_untabled_native_class_name(const char *n) {
  return n && (sp_streq(n, "Monitor") || (sp_streq(n, "OpenStruct") && sp_feature_required("ostruct")));
}

int is_builtin_module_const_name(const char *n) {
  if (!n) return 0;
  static const char *const names[] = {
    "Kernel", "Comparable", "Enumerable", "Math", "Marshal", "FileTest", "Errno", "Warning",
    "ObjectSpace", "Process", "GC", "Signal", NULL
  };
  for (int i = 0; names[i]; i++) if (sp_streq(names[i], n)) return 1;
  return is_builtin_module_name(n);
}

/* Builtin modules whose singleton class accepts a mixin (`::Process.singleton_class.prepend(M)`,
   `::Warning.singleton_class.prepend(M)`, etc.). */
int is_builtin_module_mixin_name(const char *leaf) {
  return leaf && (sp_streq(leaf, "Process") || sp_streq(leaf, "Kernel") || sp_streq(leaf, "Math") ||
                  sp_streq(leaf, "GC") || sp_streq(leaf, "Signal") || sp_streq(leaf, "Warning"));
}

/* Top-level explicit-receiver mixin on a builtin class (`String.prepend(M)`,
   `Float.send(:include, M)`, `Fiber.prepend(M)`) or builtin module singleton
   (`::Math.singleton_class.prepend(M)`): returns the builtin's direct leaf name
   (only for direct ConstantReadNode or `::`-rooted ConstantPathNode, keeping
   `AliasObject = Object; AliasObject.include M` refused), or NULL. */
const char *builtin_explicit_mixin_name(const NodeTable *nt, int st, int *is_sclass) {
  if (is_sclass) *is_sclass = 0;
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "block") >= 0 || nt_safe_nav(nt, st)) return NULL;
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  const char *nm = nt_str(nt, st, "name");
  int first = 0;
  if (nm && is_send_family(nm)) {
    if (an < 2 || !av || nt_kind(nt, av[0]) != NK_SymbolNode) return NULL;
    nm = nt_str(nt, av[0], "value");
    if (!nm || (!sp_streq(nm, "include") && !sp_streq(nm, "prepend"))) return NULL;
    first = 1;
  }
  if (!nm || (!sp_streq(nm, "include") && !sp_streq(nm, "prepend"))) return NULL;
  if (an - first < 1 || !av) return NULL;
  for (int i = first; i < an; i++)
    if (!nt_is_const_ref_kind(nt_kind(nt, av[i]))) return NULL;
  int recv = nt_ref(nt, st, "receiver"), sg = 0;
  if (recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_SINGLETON_CLASS) &&
      nt_ref(nt, recv, "arguments") < 0 && nt_ref(nt, recv, "block") < 0 && !nt_safe_nav(nt, recv)) {
    sg = 1;
    recv = nt_ref(nt, recv, "receiver");
  }
  if (recv < 0) return NULL;
  NodeKind rk = nt_kind(nt, recv);
  if (rk != NK_ConstantReadNode && !(rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0))
    return NULL;
  const char *leaf = nt_str(nt, recv, "name");
  if (!leaf) return NULL;
  if (sg) {
    if (!is_builtin_module_mixin_name(leaf)) return NULL;
  } else {
    int ok = (is_builtin_reopen_name(leaf) && !sp_streq(leaf, "Class")) ||
             sp_streq(leaf, "Fiber") || sp_streq(leaf, "Thread");
    if (!ok) return NULL;
  }
  if (is_sclass) *is_sclass = sg;
  return leaf;
}

static int tio_body_has_ivar(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  if (nt_is_ivar_kind(nt_kind(nt, node))) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); )
      if (tio_body_has_ivar(nt, _ch)) return 1; }
  return 0;
}

/* Is bare top-level `include M1, ...` in an unconditionally loaded file
   eligible to be treated as `Object.include(M1, ...)`: program modules only,
   no un-rewritten ivars, no `append_features` of the program's, and no
   `autoload` call in the program? (An `included` hook fires as main's.) */
int toplevel_include_object_eligible(Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 ||
      nt_ref(nt, st, "block") >= 0 || nt_safe_nav(nt, st)) return 0;
  const char *nm = nt_str(nt, st, "name");
  if (!nm || !sp_streq(nm, "include")) return 0;
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  if (an < 1 || !av) return 0;
  for (int a = 0; a < an; a++) {
    NodeKind ak = nt_kind(nt, av[a]);
    if (ak != NK_ConstantReadNode && ak != NK_ConstantPathNode) return 0;
    const char *mk = key_name(c, av[a]);
    int found = 0;
    NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
      const char *k = class_def_key(c, m);
      if (!k || !mk || !sp_streq(k, mk)) continue;
      if (tio_body_has_ivar(nt, class_def_body(nt, m))) return 0;
      found = 1;
    }
    /* (a core module by its name, Comparable, as `class Object; include Comparable; end` takes it) */
    if (!found && !(ak == NK_ConstantReadNode && is_builtin_module_name(mk))) return 0;
  }
  if (ct_method_defined(nt, "append_features")) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, cn) {
    const char *an_ = nt_str(nt, cn, "name");
    if (an_ && sp_streq(an_, "autoload")) return 0;
  }
  return 1;
}

/* Method-body `::Process.singleton_class.prepend(M)` (and Kernel/Math/GC/
   Signal/Warning): returns the builtin module name or NULL. */
const char *method_body_builtin_sclass_mixin(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "block") >= 0 || nt_safe_nav(nt, st)) return NULL;
  const char *nm = nt_str(nt, st, "name");
  if (!nm || (!sp_streq(nm, "prepend") && !sp_streq(nm, "include"))) return NULL;
  int sc = nt_ref(nt, st, "receiver");
  if (sc < 0 || nt_kind(nt, sc) != NK_CallNode || !nt_name_is(nt, sc, SYM_SINGLETON_CLASS) ||
      nt_ref(nt, sc, "arguments") >= 0 || nt_ref(nt, sc, "block") >= 0 || nt_safe_nav(nt, sc))
    return NULL;
  int recv = nt_ref(nt, sc, "receiver");
  if (recv < 0) return NULL;
  NodeKind rk = nt_kind(nt, recv);
  if (rk != NK_ConstantReadNode && !(rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0))
    return NULL;
  const char *leaf = nt_str(nt, recv, "name");
  if (!leaf || !is_builtin_module_mixin_name(leaf)) return NULL;
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  if (an != 1 || !av || !nt_is_const_ref_kind(nt_kind(nt, av[0]))) return NULL;
  return leaf;
}

/* Call `id` is a `require "time"` class parser that reads one fixed format
   -- Time.httpdate, rfc2822 / rfc822, xmlschema / iso8601, or Time.parse for
   its numeric ISO 8601 forms -- on the builtin Time, with its one argument:
   the runtime function that parses it, else NULL (not one of them, no
   `require "time"`, a wrong argument count, or a program whose Time has its
   own class method of that name). */
const char *time_strict_parser_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return NULL;
  const char *fn = is_time_native_format(name)
                   ? (is_iso8601_alias(name) ? "sp_time_s_xmlschema" : is_rfc2822_alias(name) ? "sp_time_s_rfc2822"
                                                                                       : "sp_time_s_httpdate")
                 : sp_streq(name, "parse") ? "sp_time_s_parse"
                 : NULL;
  if (!fn || !sp_feature_required("time")) return NULL;
  int recv = nt_ref(nt, id, "receiver");
  const char *rn = recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
  if (!rn || !sp_streq(rn, "Time") || nt_ref(nt, id, "block") >= 0) return NULL;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1) return NULL;
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return NULL;
  int tci = comp_core_class(c, CORE_TIME);
  if (tci >= 0 && call_target(c, id, tci, name, CT_CMETHOD, NULL) >= 0) return NULL;
  return fn;
}

/* The program's parent map (nt_parents, an_parent_map's), kept on the
   node table and updated by its edits, for an analysis that asks where a
   node sits on every round. The map is borrowed: an edit changes it under a
   caller that holds it, and an edit that replaces it (one that adds a node,
   swaps or renumbers nodes, or takes a node from the highest of two that
   hold it: nt_parents) leaves the caller the old one, freed once anything
   asks again: a caller finds what it needs from the map first and edits
   after. */
const int *comp_parent_map(Compiler *c) {
  return nt_parents((NodeTable *)c->nt);
}

/* Is node n a statement the next statement follows, so that its value is
   thrown away? Climbs from n through parentheses and statement lists
   (vp_climb over the wrappers alone) to a statement before its list's last.
   A conditional's arm, a loop's body and the like end the climb: the
   callers that ask for those use an_value_dropped. */
int comp_value_dropped(Compiler *c, int n) {
  VpUp up;
  return n >= 0 && n < c->nt->count && vp_climb(c->nt, comp_parent_map(c), n, VPS_NONE, &up) == VPU_DROPPED;
}

/* Is node n's value read for its truth alone: the test of an if, unless, while, until or ternary, an operand of !,
   or an operand of && or || there (the left of && anywhere: where it is the answer, it is false or nil)? */
int comp_value_tested(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || n >= nt->count) return 0;
  const int *par = comp_parent_map(c);
  for (int p = par[n]; p >= 0; n = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_StatementsNode) {
      int cnt = 0; nt_arr(nt, p, "body", &cnt);
      if (cnt != 1 || par[p] < 0 || nt_kind(nt, par[p]) != NK_ParenthesesNode) return 0;
    }
    else if (nt_is_cond_kind(k) || nt_is_while_or_until_kind(k)) return nt_ref(nt, p, "predicate") == n;
    else if (k == NK_CallNode)
      return nt_ref(nt, p, "receiver") == n && sp_streq(nt_str(nt, p, "name"), "!") && !an_user_defines_method(c, "!");
    else if (k == NK_AndNode && nt_ref(nt, p, "left") == n) return 1;
    else if (k != NK_ParenthesesNode && k != NK_AndNode && k != NK_OrNode) return 0;
  }
  return 0;
}


int strh_call_op(Compiler *c, int call, TyKind rt) {
  const NodeTable *nt = c->nt;
  int hash = rt == TY_STR_STR_HASH || rt == TY_INT_STR_HASH;
  if ((!hash && rt != TY_STR_ARRAY) || call < 0 || nt_kind(nt, call) != NK_CallNode) return STRH_NONE;
  const char *nm = nt_str(nt, call, "name");
  int argc, blk = nt_ref(nt, call, "block");
  const int *av = nt_call_args(nt, call, &argc);
  if (!nm || nt_argv_has(nt, av, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return STRH_NONE;
  if (hash) {
    if (argc != 1 || blk >= 0 || cplan_builtin_overridden(c, "Hash", nm)) return STRH_NONE;
    if (sp_streq(nm, "delete")) return STRH_DELETE;
    return is_aref_name(nm) || is_fetch_name(nm) ? STRH_ELEM : STRH_NONE;
  }
  int op = strh_op(nm, argc, blk < 0 ? 0 : nt_kind(nt, blk) == NK_BlockNode ? 1 : 2);
  if (op == STRH_NONE || cplan_builtin_overridden(c, "Array", nm)) return STRH_NONE;
  if (argc == 1) {
    /* (`[]` at an index known only at run time, where the call is typed a
       String: its emitter reads the element) */
    TyKind at = comp_ntype(c, av[0]);
    if (op == STRH_DELETE ? at != TY_STRING
                          : at != TY_INT && !(at == TY_POLY && is_aref_name(nm) && comp_ntype(c, call) == TY_STRING))
      return STRH_NONE;
  }
  return op;
}
/* Is node n a read of a variable (a local, an instance variable, a global, a
   constant or a class variable), which the handle element emitters can read
   again where an element is used as the slot it is? */
int strh_var_read(const NodeTable *nt, int n) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_GlobalVariableReadNode ||
         k == NK_ConstantReadNode || k == NK_ClassVariableReadNode;
}

/* Is `recv` the builtin Kernel module as call `id`'s receiver (a constant
   read of Kernel the program gives no class method of the call's name)? */
static int an_kernel_const_recv(Compiler *c, int id, int recv, int fresh) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) return 0;
  const char *rn = nt_str(nt, recv, "name");
  return rn && sp_streq(rn, "Kernel") && cplan_const_user(c, id, recv, fresh).mi < 0;
}

/* Is `recv` a receiver Kernel#` answers call `id` for: the Kernel module
   (Kernel.`("cmd")), `self` in the builtin default of a poly self dispatch
   (`in_default`), or a builtin value the call may reach private methods of.
   A backtick in an instance_eval block became `self.`("cmd")`, or a call on
   the spliced receiver's temp (ie_subtree_self_calls). Every Object has
   Kernel's private `, so a String or an Integer self answers it unless the
   program reopens that class with one; the poly default takes the receivers
   whose class has no ` of its own, which a BasicObject subclass's instance
   also reaches (its emitter raises there). A ` the program gives Object or
   Kernel, or a module the top level includes, sits above Kernel's and
   answers those receivers instead, which no arm here emits, so they keep the
   NoMethodError. So does a poly self that main extends with one, since main
   may be that self. */
int an_kernel_backtick_recv(Compiler *c, int id, int recv, int fresh, int in_default) {
  const NodeTable *nt = c->nt;
  if (an_kernel_const_recv(c, id, recv, fresh)) return 1;
  if (recv < 0) return 0;
  int ob = comp_core_class(c, CORE_OBJECT), ke = comp_core_class(c, CORE_KERNEL);
  if ((ob >= 0 && call_target(c, id, ob, "`", CT_METHODS, NULL) >= 0) ||
      (ke >= 0 && call_target(c, id, ke, "`", CT_METHODS, NULL) >= 0) ||
      comp_toplevel_mod_defines(c, id, "`", 0)) return 0;
  int self_recv = nt_kind(nt, recv) == NK_SelfNode;
  if (!self_recv && !comp_ignore_visibility(c, id)) return 0;
  TyKind rt = self_recv ? TY_POLY : infer_type(c, recv);
  /* (a spliced receiver's temp held boxed, as an Integer is under
     --int-overflow=promote, is a poly self too) */
  if (rt == TY_POLY) return in_default && !comp_toplevel_mod_defines(c, id, "`", 1);
  const char *cn = rt == TY_CLASS || ty_is_object(rt) ? NULL : builtin_class_of_type(rt);
  if (!cn) return 0;
  int ci = comp_builtin_class_named(c, cn);
  return ci < 0 || call_target(c, id, ci, "`", CT_METHODS, NULL) < 0;
}

/* The instantiated BasicObject subclasses whose chain has no method `name`
   (a malloc'd list the caller frees, NULL for none), their count in *n: the
   receivers a poly dispatch's builtin default reaches that have no Kernel
   method of the name. */
int *an_blank_slates_lacking(Compiler *c, const char *name, int *n) {
  int *out = NULL, cap = 0;
  *n = 0;
  mtab_enter(c);   /* (the candidate owner of the blank slates that lack name: every class is asked by design, no call's question) */
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated || !class_is_blank_slate(c, k) || comp_method_in_chain(c, k, name, NULL) >= 0)
      continue;
    SP_VEC_ENSURE(out, cap, *n + 1, 8);
    out[(*n)++] = k;
  }
  mtab_leave(c);
  return out;
}

/* The String a `super` in a ` override (call `id` in scope `s`) hands
   Kernel#`: 1 for super(x) with one plain argument (*arg is x), 2 for a
   zero-argument super in a def of one required parameter and nothing
   else, 0 for any other shape, -1 where no Kernel#` is above self. */
int an_super_backtick_shape(Compiler *c, int id, const Scope *s, int *arg) {
  const NodeTable *nt = c->nt;
  *arg = -1;
  /* a BasicObject instance has no Kernel above it: NoMethodError */
  if (!s->is_cmethod && s->class_id >= 0 && class_is_blank_slate(c, s->class_id)) return -1;
  if (nt_kind(nt, id) == NK_SuperNode) {
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an != 1 || nt_ref(nt, id, "block") >= 0) return 0;
    NodeKind ak = nt_kind(nt, av[0]);
    if (nt_is_nonpos_arg_kind(ak)) return 0;
    *arg = av[0];
    return 1;
  }
  if (nt_kind(nt, id) != NK_ForwardingSuperNode) return 0;
  if (s->nparams != 1 || s->rest_idx >= 0 || s->kwrest_idx >= 0 || s->pdefault[0] >= 0) return 0;
  int pn = s->def_node >= 0 && nt_kind(nt, s->def_node) == NK_DefNode ? nt_ref(nt, s->def_node, "parameters") : -1;
  if (pn >= 0) {
    int rn = 0, kn = 0;
    nt_arr(nt, pn, "requireds", &rn);
    nt_arr(nt, pn, "keywords", &kn);
    if (rn != 1 || kn != 0 || nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, pn, "keyword_rest") >= 0) return 0;
  }
  return 2;
}

/* The method name a `&:name` / `&(:name)` / `&:"name"` / `&:name.to_proc`
   BlockArgumentNode lowers to `{ |_spx| _spx.name }` for; NULL for any
   other node (such as `&:+` or `&blk`). Matches spinel_parse.c's
   sp_sym_proc_name so load-graph row checks agree before and after lowering. */
const char *nt_sym_proc_name(const NodeTable *nt, int id) {
  if (id < 0 || nt_kind(nt, id) != NK_BlockArgumentNode) return NULL;
  int e = nt_paren_single(nt, nt_ref(nt, id, "expression"));
  if (e >= 0 && nt_kind(nt, e) == NK_CallNode) {
    int recv = nt_ref(nt, e, "receiver");
    const char *nm = nt_str(nt, e, "name");
    if (recv >= 0 && nt_kind(nt, recv) == NK_SymbolNode &&
        nt_ref(nt, e, "arguments") < 0 && nt_ref(nt, e, "block") < 0 &&
        nm && is_to_proc_name(nm) && !nt_int(nt, e, "own_to_proc", 0))
      e = recv;
  }
  if (e < 0 || nt_kind(nt, e) != NK_SymbolNode) return NULL;
  const char *s = nt_str(nt, e, "value");
  if (!s) return NULL;
  size_t n = nt_str_len(nt, e, "value");
  if (n == 0 || strlen(s) != n) return NULL;
  int word = 1;
  for (size_t i = 0; i < n; i++)
    if (!sp_word_char(s[i]) && s[i] != '?' && s[i] != '!' && (unsigned char)s[i] < 0x80)
      word = 0;
  if (!word && !(n == 2 && (s[0] == '-' || s[0] == '+') && s[1] == '@') && !(n == 1 && s[0] == '~'))
    return NULL;
  return s;
}

/* ---- The lowerings onto a library's method (builtin_names.h, LowerRow) ----
   Whether call `call` passes lo..hi arguments (hi -1: no bound; no
   ArgumentsNode counts as none) of the kinds `flags` allows, and has the
   block and the receiver they ask for. */
static int lower_args_fit(const NodeTable *nt, int call, int lo, int hi, unsigned flags) {
  int a = nt_ref(nt, call, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if (an < lo || (hi >= 0 && an > hi)) return 0;
  int blk = nt_ref(nt, call, "block");
  if ((flags & LR_NO_BLOCK) && blk >= 0) return 0;
  if ((flags & LR_BLOCK) && blk < 0) return 0;
  int sym_blk = blk >= 0 && nt_sym_proc_name(nt, blk) != NULL;
  if ((flags & LR_BLOCK_LITERAL) && !sym_blk && (blk < 0 || nt_kind(nt, blk) != NK_BlockNode)) return 0;
  if ((flags & LR_BREAKS) && (blk < 0 || nt_kind(nt, blk) != NK_BlockNode)) return 0;
  if ((flags & LR_HAS_RECV) && nt_ref(nt, call, "receiver") < 0) return 0;
  if ((flags & LR_NO_ARGS) && a >= 0) return 0;
  if ((flags & LR_KWHASH) && nt_argv_kwh(nt, av, an) < 0 &&
      !(an >= 2 && nt_kind(nt, av[an - 1]) == NK_HashNode)) return 0;
  for (int i = 0; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if ((flags & (LR_NO_SPLAT | LR_PLAIN_ARGS)) && k == NK_SplatNode) return 0;
    if ((flags & LR_SPLATS) && k != NK_SplatNode) return 0;
    if ((flags & LR_PLAIN_ARGS) && (k == NK_KeywordHashNode || k == NK_BlockArgumentNode)) return 0;
  }
  if ((flags & LR_BREAKS) && vp_first_jump(nt, nt_ref(nt, blk, "body"), VJ_BREAK) < 0 &&
      vp_first_jump(nt, nt_ref(nt, blk, "body"), VJ_RETURN | VJ_BLOCKS_AS_PROCS) < 0) return 0;
  return 1;
}
/* Is `n` the constant read `name` (bare or top-level rooted `::name`)? */
static int lower_const_is(const NodeTable *nt, int n, const char *name) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k != NK_ConstantReadNode && !(k == NK_ConstantPathNode && nt_ref(nt, n, "parent") < 0))
    return 0;
  const char *cn = nt_str(nt, n, "name");
  return cn && sp_streq(cn, name);
}
/* The row of `family` whose shape call `id` has, or NULL: the desugar that
   lowers the family asks it before its own value, type and program tests. */
/* Does a write of local `rd` give it a blockless call's Enumerator whose name is none of `srcs` (the sources a row
   walks): `h = %w[a b].collect`? (A write of the name in another method or class body is another local's; for a read
   no slot holds, whose method is not known, each write of the name counts.) */
static int lower_local_other_source(const NodeTable *nt, int rd, const char *const *srcs) {
  const char *vn = nt_str(nt, rd, "name");
  if (!vn) return 0;
  const int *par = nt_parents_pin(nt);
  int own = par && par[rd] >= 0, frame = own ? ll_frame_def(NULL, nt, par, rd) : -1, other = 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    if (other) break;
    if (!sp_streq(nt_str(nt, w, "name"), vn)) continue;
    if (own && ll_frame_def(NULL, nt, par, w) != frame) continue;
    int v = nt_ref(nt, w, "value");
    while (v >= 0 && nt_kind(nt, v) == NK_ParenthesesNode) {
      int b = nt_ref(nt, v, "body"), n = 0;
      const int *st = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &n) : NULL;
      v = n ? st[n - 1] : -1;
    }
    if (v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0 || nt_ref(nt, v, "receiver") < 0) continue;
    const char *m = nt_str(nt, v, "name");
    int k = 0;
    while (m && srcs[k] && !sp_streq(m, srcs[k])) k++;
    other = m && !srcs[k];
  }
  nt_parents_unpin(nt);
  return other;
}
const LowerRow *lower_row_nt(const NodeTable *nt, int id, int family) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return NULL;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return NULL;
  int recv = nt_ref(nt, id, "receiver");
  const LowerRow *r;
  for (int i = 0; (r = lower_row_at(i)) != NULL; i++) {
    if (r->family != family || !sp_streq(r->name, nm) || !lower_row_loaded(r)) continue;
    if (r->recv == LR_RECV_NONE && recv >= 0) continue;
    if (r->recv == LR_RECV_SOME && recv < 0) continue;
    if (r->recv == LR_RECV_CONST && !lower_const_is(nt, recv, r->recv_name)) continue;
    if (r->recv == LR_RECV_CALL) {
      const char *rn = recv >= 0 && nt_kind(nt, recv) == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
      if (!rn || !sp_streq(rn, r->recv_name)) continue;
      if (r->recv_const && !lower_const_is(nt, nt_ref(nt, recv, "receiver"), r->recv_const)) continue;
      if (!lower_args_fit(nt, recv, r->rargc_min, r->rargc_max, r->rflags)) continue;
    }
    /* (an each on a held Enumerator, lowered onto the local that holds its source: that source's call) */
    int rc = r->recv_calls ? (int)nt_int(nt, id, "enum_held_src", -1) : -1;
    if (rc < 0) rc = recv;
    if (r->recv_calls && rc >= 0 && nt_kind(nt, rc) == NK_CallNode && nt_ref(nt, rc, "block") < 0) {
      const char *rn = nt_str(nt, rc, "name");
      int k = 0;
      while (rn && r->recv_calls[k] && !sp_streq(rn, r->recv_calls[k])) k++;
      if (!rn || !r->recv_calls[k]) continue;
    }
    /* (...and a local's: one a write of the name gives the Enumerator of another source, `h = a.collect`, whose
       with_index answers that source's values, is not a plain walk either) */
    if (r->recv_calls && rc >= 0 && nt_kind(nt, rc) == NK_LocalVariableReadNode && lower_local_other_source(nt, rc, r->recv_calls))
      continue;
    if (!lower_args_fit(nt, id, r->argc_min, r->argc_max, r->flags)) continue;
    return r;
  }
  return NULL;
}
/* Is the class method the family's rows lower to defined: its library spliced
   by the parser, which matched a call of the row's shape? Only the library's
   def answers (node_bi: a node of a builtins/ file), not a program's of the
   same name. (The rows of a family can lower to methods of their own, and
   the parser splices the ones the calls name: IO.pipe with a block and
   IO.pipe with encodings.) */
int lower_row_spliced(const NodeTable *nt, int family) {
  const LowerRow *r;
  for (int i = 0; (r = lower_row_at(i)) != NULL; i++) {
    if (r->family != family) continue;
    NT_FOREACH_KIND(nt, NK_DefNode, d)
      if (nt_int(nt, d, "node_bi", 0) && nt_ref(nt, d, "receiver") >= 0 && nt_str(nt, d, "name") &&
          sp_streq(nt_str(nt, d, "name"), r->target))
        return 1;
  }
  return 0;
}

/* SPINEL_LOWER_ROWS_CHECK, in the table modes: the load graph matches the
   rows on each call's parse before the table exists (spinel_parse.c's
   sp_pm_row_fits) and notes the rows it matched on the call's node
   (`lr_rows`, a mask of row indices). For each family the first row so
   noted must be the one lower_row_nt matches on the node, as flatten made
   it. Each disagreement is reported with its place, then the count; the
   number of disagreements. */
int lower_rows_check(const NodeTable *nt) {
  int calls = 0, bad = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    long long mask = nt_int(nt, id, "lr_rows", -1);
    if (mask < 0) continue;
    calls++;
    for (int fam = LR_SYSTEM_OPTIONS; fam <= LR_TO_SET; fam++) {
      const LowerRow *a = NULL, *r;
      for (int i = 0; i < LOWER_ROWS_MASK_BITS && !a && (r = lower_row_at(i)) != NULL; i++)
        if (r->family == fam && (mask >> i & 1)) a = r;
      const LowerRow *b = lower_row_nt(nt, id, fam);
      if (a == b) continue;
      /* (a local receiver that a write gives another source's Enumerator: lower_row_nt leaves it out on purpose,
         which the parse, matching one call at a time, cannot see) */
      int rc = nt_ref(nt, id, "receiver");
      if (a && !b && a->recv_calls && rc >= 0 && nt_kind(nt, rc) == NK_LocalVariableReadNode &&
          lower_local_other_source(nt, rc, a->recv_calls))
        continue;
      bad++;
      int f = (int)nt_int(nt, id, "node_file", 0);
      fprintf(stderr, "lower-rows-check: %s:%lld:%lld `%s`: the parse matches %s, the node %s\n",
              f >= 0 && f < nt->nfiles && nt->files[f] ? nt->files[f] : "?", nt_int(nt, id, "node_line", 0),
              nt_int(nt, id, "node_col", 0), nt_str(nt, id, "name"), a ? a->target : "no row", b ? b->target : "no row");
    }
  }
  if (lower_row_at(LOWER_ROWS_MASK_BITS)) {
    fprintf(stderr, "lower-rows-check: the rows past %d are not checked (the mask is full)\n", LOWER_ROWS_MASK_BITS);
    bad++;
  }
  fprintf(stderr, "lower-rows-check: %d calls, %d disagreements\n", calls, bad);
  return bad;
}

/* ---- may a `loop { }` body raise StopIteration? ----
   Kernel#loop rescues StopIteration, so its emitters open a setjmp frame,
   and every local the body writes and reads after is volatile. A body
   nothing in which can raise StopIteration needs neither. What raises it:
   an external iteration (`e.next`, peek, next_values, peek_values), a push
   to a closed Queue (ClosedQueueError is one), a `raise` of such a class or
   of one the program does not name, a send whose name is computed, and a
   method of the program whose body does (si_facts), reached as emission
   reaches it: the class of a typed receiver, a reopened builtin's, or, on a
   boxed one, every method of the name. A block given to a call that runs
   it there is part of the code it sits in. One the call keeps to run later
   (a lambda, `proc`, `Hash.new { }`, a thread's, a method's `&blk`) may run
   inside any loop: when one such can raise StopIteration (or a Method
   object may run any method), no body is known not to, and when none can,
   a Proc call cannot either. A yield in a loop's body runs the caller's
   block, which may be neither, so it counts as raising. */
static const char *const si_iter_names[] = { "next", "peek", "next_values", "peek_values", NULL };
static const char *const si_queue_names[] = { "push", "<<", "enq", NULL };
static const char *const si_dyn_names[] = { "send", "__send__", "public_send", "eval", "define_method", NULL };
static const char *const si_callable_names[] = { "method", "public_method", "instance_method", "to_proc", "curry", NULL };
/* calls that keep their block to run later */
static const char *const si_keep_names[] = {
  "new", "proc", "lambda", "define_method", "define_singleton_method", "at_exit", "trap", "start", "fork",
  "default_proc=", "define_finalizer", "to_enum", "enum_for", NULL };
/* methods the runtime calls on an object of the program's (to_s for
   interpolation, <=> for sort, each for Enumerable, ...): when one of a
   program class's raises StopIteration, no body is known not to */
static const char *const si_protocol_names[] = {
  "to_s", "inspect", "==", "!=", "eql?", "equal?", "hash", "<=>", "===", "=~", "each", "coerce",
  "to_ary", "to_a", "to_str", "to_proc", "to_h", "to_hash", "to_int", "to_i", "to_f", "to_sym",
  "method_missing", "respond_to?", "respond_to_missing?", "initialize_copy", "initialize_dup",
  "initialize_clone", "succ", "<", ">", "<=", ">=", "+", "-", "*", "/", "%", "**", NULL };

/* May a `raise` of the class constant ref raise a StopIteration? */
static int si_class_may_stop(Compiler *c, int ref, int depth) {
  const char *nm = key_name(c, ref);
  if (!nm || depth > 64) return 1;
  if (sp_streq(nm, "StopIteration") || sp_streq(nm, "ClosedQueueError")) return 1;
  /* (a read or a path asks the node: a nested class's leaf, `raise SSLError`
     in OpenSSL::SSL, names no class by itself, and was taken for one that
     may stop) */
  NodeKind rk = nt_kind(c->nt, ref);
  int k = nt_is_const_ref_kind(rk) ? const_node_class_index(c, ref) : -1;
  if (k < 0) return !is_builtin_exception_name(nm);
  for (int d = 0; k >= 0 && d < 64; d++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->name && (sp_streq(ci->name, "StopIteration") || sp_streq(ci->name, "ClosedQueueError"))) return 1;
    if (ci->parent >= 0) { k = ci->parent; continue; }
    int sup = class_def_super(c->nt, ci->def_node);
    if (sup < 0) return 0;
    NodeKind sk = nt_kind(c->nt, sup);
    if (!nt_is_const_ref_kind(sk)) return 1;
    return si_class_may_stop(c, sup, depth + 1);
  }
  return 1;
}
/* May `raise` call id raise one? Only a class literal (or its `.new`) or a
   message String says it cannot. */
static int si_raise_may_stop(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (argc == 0) return 1;   /* re-raises what is being handled */
  int a = argv[0];
  NodeKind ak = nt_kind(nt, a);
  if (ak == NK_StringNode || ak == NK_InterpolatedStringNode) return 0;
  if (ak == NK_CallNode && nt_ref(nt, a, "receiver") >= 0 && nt_str(nt, a, "name") &&
      (nt_name_is(nt, a, SYM_NEW) || sp_streq(nt_str(nt, a, "name"), "exception")))
    a = nt_ref(nt, a, "receiver"), ak = nt_kind(nt, a);
  if (!nt_is_const_ref_kind(ak)) return 1;
  return si_class_may_stop(c, a, 0);
}

/* Walk subtree id: 1 when it may raise StopIteration itself. A call of a
   method of the program goes to `targets` of scope `from` when building
   (from >= 0), and counts as raising when that method does otherwise. */
static void si_target(SiFacts *f, int from, int mi, int *hit) {
  if (mi < 0 || mi >= f->nscopes) { *hit = 1; return; }
  /* (probing: a target that captures the block as `&blk`) */
  if (f->probe) { const char *bp = f->c->scopes[mi].blk_param; if ((bp && bp[0]) || f->capt[mi]) *hit = 1; return; }
  if (from < 0) { if (f->raises[mi]) *hit = 1; return; }
  SP_VEC_ENSURE(f->tg[from], f->ctg[from], f->ntg[from] + 1, 8);
  f->tg[from][f->ntg[from]++] = mi;
}
/* the methods named nm, and those an `alias` gives the name */
static void si_by_name_d(SiFacts *f, int from, const char *nm, int *hit, int depth) {
  int e = nm ? anh_find(&f->names, nm) : -1;
  for (int s = e >= 0 ? f->head[e] : -1; s >= 0 && !*hit; s = f->next[s]) si_target(f, from, s, hit);
  int a = nm ? anh_find(&f->alnames, nm) : -1;
  for (int x = a >= 0 ? f->alhead[a] : -1; x >= 0 && !*hit; x = f->alnext[x]) {
    /* (two names swapped lead back here: taken to raise) */
    if (depth > 6 || str_in(f->alold[x], si_iter_names)) *hit = 1;
    else si_by_name_d(f, from, f->alold[x], hit, depth + 1);
  }
}
static void si_by_name(SiFacts *f, int from, const char *nm, int *hit) { si_by_name_d(f, from, nm, hit, 0); }
static void si_call_targets(Compiler *c, SiFacts *f, int from, int id, const char *nm, int r, TyKind rt, int *hit) {
  const NodeTable *nt = c->nt;
  if (r >= 0 && sp_streq(nm, "new") && (nt_is_const_ref_kind(nt_kind(nt, r)))) {
    int k = const_node_class_index(c, r);
    if (k >= 0) {
      int mi = cplan_hook_target(c, id, k, "initialize", NULL);
      if (mi >= 0) si_target(f, from, mi, hit);
      return;
    }
  }
  if (r < 0) {
    int mi = comp_self_call_mi(c, id, nm);
    const Scope *sc = comp_scope_of(c, id);
    /* (in a class, self may be a subclass's, whose own method or a module's it includes answers) */
    if (mi >= 0) si_target(f, from, mi, hit);
    if (!*hit && (mi < 0 || (sc && sc->class_id >= 0))) si_by_name(f, from, nm, hit);
    return;
  }
  if (ty_is_object(rt)) {
    /* the class's own (or inherited) method, and a subclass's override,
       which a value of the class may be: among the methods of the name, not
       a scan of every class per call */
    int k = ty_object_class(rt);
    int mi = call_target(c, id, k, nm, 0, NULL);
    if (mi >= 0) si_target(f, from, mi, hit);
    if (!*hit && anh_find(&f->alnames, nm) >= 0) { si_by_name(f, from, nm, hit); return; }
    int e = anh_find(&f->names, nm);
    for (int s = e >= 0 ? f->head[e] : -1; s >= 0 && !*hit; s = f->next[s]) {
      int sk = c->scopes[s].class_id;
      if (s != mi && sk >= 0 && sk != k && is_descendant(c, sk, k)) si_target(f, from, s, hit);
    }
    return;
  }
  if (rt == TY_POLY || rt == TY_UNKNOWN || rt == TY_NIL) { si_by_name(f, from, nm, hit); return; }
  for (int i = 0; i < f->nreopen && !*hit; i++) {
    int mi = call_target(c, id, f->reopen[i], nm, 0, NULL);
    if (mi >= 0) si_target(f, from, mi, hit);
  }
}
static int si_walk(Compiler *c, SiFacts *f, int from, int id, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nt->count) return 0;
  if (depth > 2000) return 1;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_scope_owner_kind(k)) return 0;
  if (k == NK_YieldNode && f->in_loop) return 1;
  int hit = 0;
  if (nt_is_super_kind(k)) {
    Scope *sc = comp_scope_of(c, id);
    if (!sc) return 1;
    si_by_name(f, from, sc->name, &hit);
  }
  else if (k == NK_BlockArgumentNode) {
    int e = nt_ref(nt, id, "expression");
    const char *sym = e >= 0 && nt_kind(nt, e) == NK_SymbolNode ? nt_str(nt, e, "value") : NULL;
    if (sym && str_in(sym, si_iter_names)) return 1;
    if (sym) si_by_name(f, from, sym, &hit);
  }
  else if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    int r = nt_ref(nt, id, "receiver");
    TyKind rt = r >= 0 ? comp_ntype(c, r) : TY_UNKNOWN;
    if (!nm || str_in(nm, si_dyn_names)) return 1;
    if (str_in(nm, si_iter_names) && !(rt == TY_INT || rt == TY_FLOAT || rt == TY_STRING)) return 1;
    if (str_in(nm, si_queue_names) && (rt == TY_QUEUE || (f->queues && (ty_is_untyped(rt))))) return 1;
    if (r < 0 && is_raise_alias(nm) && si_raise_may_stop(c, id)) return 1;
    si_call_targets(c, f, from, id, nm, r, rt, &hit);
  }
  if (hit) return 1;
  for (int j = 0, _nr = nt_num_refs(nt, id); j < _nr; j++) if (si_walk(c, f, from, nt_ref_at(nt, id, j), depth + 1)) return 1;
  for (int j = 0, _na = nt_num_arrs(nt, id); j < _na; j++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, id, j, &_an);
    for (int i = 0; i < _an; i++) if (si_walk(c, f, from, _ids[i], depth + 1)) return 1;
  }
  return 0;
}

/* Does subtree id hold a yield (not one of a def inside it)? A yield in a
   block there calls the same method's block: in_blocks 0 leaves those out,
   for a caller that asks of the value the subtree itself answers. */
int nt_subtree_yields(const NodeTable *nt, int id, int in_blocks) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (k == NK_YieldNode) return 1;
  if (nt_is_scope_owner_kind(k) || (!in_blocks && nt_is_block_kind(k))) return 0;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch);) if (nt_subtree_yields(nt, ch, in_blocks)) return 1;
  return 0;
}
/* The body of the block or lambda node id when it is kept to run later
   (si_facts), else -1. A `loop`'s own block is its own loop's question. */
static int si_kept_body(Compiler *c, SiFacts *f, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LambdaNode) return nt_ref(nt, id, "body");
  if (k != NK_CallNode) return -1;
  const char *nm = nt_str(nt, id, "name");
  int blk = nt_ref(nt, id, "block");
  if (!nm || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  int r = nt_ref(nt, id, "receiver");
  if (sp_streq(nm, "loop") && r < 0) return -1;
  if (!f->lazy && !str_in(nm, si_keep_names)) {
    int capt = 0;
    f->probe = 1;
    si_call_targets(c, f, -1, id, nm, r, r >= 0 ? comp_ntype(c, r) : TY_UNKNOWN, &capt);
    f->probe = 0;
    if (!capt) return -1;
  }
  return nt_ref(nt, blk, "body");
}

static int si_prelude_scope(Compiler *c, const Scope *sc) {
  return ext_def_in_builtins(c->nt, sc->def_node);
}

/* Once per compile, at the first ask (emission: the types have settled). */
static void si_facts(Compiler *c) {
  const NodeTable *nt = c->nt;
  SiFacts *f = &an_util_caches(c)->si;
  if (f->nscopes == c->nscopes && f->count == nt->count) return;
  si_facts_free(f);
  int ns = c->nscopes;
  f->c = c; f->nscopes = ns; f->count = nt->count;
  f->raises = (char *)sp_xmalloc((size_t)ns + 1);
  f->next = (int *)sp_xmalloc(sizeof(int) * ((size_t)ns + 1));
  f->head = (int *)sp_xmalloc(sizeof(int) * ((size_t)ns + 1));
  f->reopen = (int *)sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f->tg = (int **)sp_xcalloc((size_t)ns + 1, sizeof(int *));
  f->ntg = (int *)sp_xcalloc((size_t)ns + 1, sizeof(int));
  f->ctg = (int *)sp_xcalloc((size_t)ns + 1, sizeof(int));
  f->loop_memo = (signed char *)sp_xmalloc((size_t)nt->count + 1);
  f->capt = (char *)sp_xcalloc((size_t)ns + 1, 1);
  if (f->loop_memo) memset(f->loop_memo, -1, (size_t)nt->count + 1);
  if (!f->loop_memo || !f->capt || !f->raises || !f->next || !f->head || !f->reopen || !f->tg || !f->ntg || !f->ctg) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int s = 0; s < ns; s++) {
    Scope *sc = &c->scopes[s];
    f->raises[s] = 0; f->next[s] = -1;
    if (!sc->name || sc->def_node < 0) continue;
    int e = anh_find(&f->names, sc->name);
    if (e < 0) { anh_add(&f->names, sc->name); e = anh_find(&f->names, sc->name); f->head[e] = -1; }
    f->next[s] = f->head[e]; f->head[e] = s;
  }
  int nal = 0;
  for (int k = 0; k < c->nclasses; k++) nal += c->classes[k].naliases;
  f->alhead = (int *)sp_xmalloc(sizeof(int) * ((size_t)nal + 1));
  f->alnext = (int *)sp_xmalloc(sizeof(int) * ((size_t)nal + 1));
  f->alold = (const char **)sp_xmalloc(sizeof(char *) * ((size_t)nal + 1));
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++) {
      const char *an = c->classes[k].alias_new[i], *ao = c->classes[k].alias_old[i];
      if (!an || !ao) continue;
      int e = anh_find(&f->alnames, an);
      if (e < 0) { anh_add(&f->alnames, an); e = anh_find(&f->alnames, an); f->alhead[e] = -1; }
      f->alold[f->nal] = ao; f->alnext[f->nal] = f->alhead[e]; f->alhead[e] = f->nal++;
    }
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].name && c->classes[k].def_node >= 0 && is_builtin_class_name(c->classes[k].name)) f->reopen[f->nreopen++] = k;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = (nt_is_const_ref_kind(k)) ? key_name(c, id) : NULL;
    if (nm && (sp_streq(nm, "Queue") || sp_streq(nm, "SizedQueue") || sp_streq(nm, "ClosedQueueError"))) f->queues = 1;
    if (k == NK_CallNode && nt_name_is(nt, id, SYM_LAZY)) f->lazy = 1;
  }
  /* each method's own verdict and the methods it may call, then its callers,
     back along those edges */
  int nw = 0;
  int *work = sp_xmalloc(sizeof(int) * ((size_t)ns + 1));
  for (int s = 0; s < ns; s++) {
    Scope *sc = &c->scopes[s];
    if (!sc->name || sc->def_node < 0) continue;
    if (si_walk(c, f, s, nt_ref(nt, sc->def_node, "body"), 0)) { f->raises[s] = 1; work[nw++] = s; }
  }
  int *rhead = (int *)sp_xmalloc(sizeof(int) * ((size_t)ns + 1)), nedge = 0;
  for (int s = 0; s < ns; s++) { rhead[s] = -1; nedge += f->ntg[s]; }
  int *rfrom = (int *)sp_xmalloc(sizeof(int) * ((size_t)nedge + 1)), *rnext = (int *)sp_xmalloc(sizeof(int) * ((size_t)nedge + 1));
  if (!rhead || !rfrom || !rnext) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int s = 0, x = 0; s < ns; s++)
    for (int i = 0; i < f->ntg[s]; i++, x++) {
      int t = f->tg[s][i];
      rfrom[x] = s; rnext[x] = rhead[t]; rhead[t] = x;
    }
  while (nw > 0) {
    int t = work[--nw];
    for (int x = rhead[t]; x >= 0; x = rnext[x])
      if (!f->raises[rfrom[x]]) { f->raises[rfrom[x]] = 1; work[nw++] = rfrom[x]; }
  }
  free(work); free(rhead); free(rfrom); free(rnext);
  /* a program class's method the runtime calls back */
  for (int s = 0; s < ns && !f->all; s++) {
    Scope *sc = &c->scopes[s];
    if (f->raises[s] && sc->name && str_in(sc->name, si_protocol_names) && !si_prelude_scope(c, sc)) f->all = 1;
  }
  /* a block kept to run later, or a lambda, or a Method object, which may
     run any method. Every block is kept in a program that makes a lazy
     chain, and every block a method the call may reach keeps: one it
     captures as `&blk`, or one a block it keeps yields to (whose yield then
     runs that block later), until no more methods keep theirs. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && str_in(nm, si_callable_names)) { f->all = 1; return; }
  }
  for (int grew = 1; grew; ) {
    grew = 0;
    for (int id = 0; id < nt->count; id++) {
      int body = si_kept_body(c, f, id);
      if (body < 0 || !nt_subtree_yields(nt, body, 1)) continue;
      Scope *sc = comp_scope_of(c, id);
      int mi = sc ? (int)(sc - c->scopes) : -1;
      if (mi >= 0 && mi < ns && !f->capt[mi]) { f->capt[mi] = 1; grew = 1; }
    }
  }
  for (int id = 0; id < nt->count && !f->all; id++) {
    int body = si_kept_body(c, f, id);
    if (body >= 0 && si_walk(c, f, -1, body, 0)) f->all = 1;
  }
  /* a walk over an Enumerator raises its block's StopIteration where the generator yielded, inside any loop there */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (f->all) return;
    if (r >= 0 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && comp_ntype(c, r) == TY_ENUMERATOR &&
        si_walk(c, f, -1, nt_ref(nt, blk, "body"), 0)) f->all = 1;
  }
}

/* See analyze.h. */
int loop_may_stop(Compiler *c, int loop_call) {
  int blk = nt_ref(c->nt, loop_call, "block");
  if (blk < 0 || nt_kind(c->nt, blk) != NK_BlockNode) return 1;
  si_facts(c);
  SiFacts *f = &an_util_caches(c)->si;
  if (f->all) return 1;
  /* (asked per scope by the volatile analysis and again by the emitters) */
  if (loop_call < f->count && f->loop_memo[loop_call] >= 0) return f->loop_memo[loop_call];
  f->in_loop = 1;
  int r = si_walk(c, f, -1, nt_ref(c->nt, blk, "body"), 0);
  f->in_loop = 0;
  if (loop_call < f->count) f->loop_memo[loop_call] = (signed char)r;
  return r;
}

/* Is id a statement whose value nothing reads? The last one of a body is what holds the body's to answer: a method's
   or a block's is read, and an `if`, a `begin` or parentheses answer it in turn. */
static int stmt_value_unread(const NodeTable *nt, const int *par, int id) {
  for (int d = 0; d < 2000; d++) {
    int up = par[id];
    if (up < 0) return 1;
    NodeKind k = nt_kind(nt, up);
    if (k == NK_StatementsNode) {
      int n = 0; const int *body = nt_arr(nt, up, "body", &n);
      if (!(n > 0 && body[n - 1] == id)) return 1;
    }
    else if (k == NK_ProgramNode || k == NK_EnsureNode) return 1;
    /* (their bodies' values go nowhere; a condition or a collection is read) */
    else if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode) return nt_kind(nt, id) == NK_StatementsNode;
    else if (k == NK_WhenNode || k == NK_RescueNode) {
      if (nt_kind(nt, id) != NK_StatementsNode && nt_kind(nt, id) != NK_RescueNode) return 0;
    }
    else if (nt_is_cond_kind(k) || k == NK_CaseNode || k == NK_CaseMatchNode) {
      if (nt_ref(nt, up, "predicate") == id) return 0;
    }
    else if (k != NK_ElseNode && k != NK_InNode && k != NK_BeginNode && k != NK_ParenthesesNode) return 0;
    id = up;
  }
  return 0;
}
/* Is the call id Kernel's `loop` with a block? One written `Kernel.loop` too, whose receiver desugar_kernel_recv drops. */
static int kernel_loop_written(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return cplan_kernel_loop(c, id);
  const char *rn = nt_kind(nt, recv) == NK_ConstantReadNode ? key_name(c, recv) : NULL;
  return rn && sp_streq(rn, "Kernel") && nt_ref(nt, id, "block") >= 0 && cplan_const_user(c, id, recv, 1).mi < 0;
}
/* See analyze.h. */
void mark_stopped_loops(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int id = an_calls_named_first(c, "loop"); id >= 0; id = an_calls_named_next(id))
    if (kernel_loop_written(c, id) && !stmt_value_unread(nt, nt_parents(nt), id) && loop_may_stop(c, id))
      nt_node_set_int(nt, id, "loop_stops", 1);
  if (c->an_util) c->an_util->si.count = -1;   /* (asked again of the settled types, by the emitters) */
}

/* See analyze_internal.h. */
int respond_to_literal_shape(const NodeTable *nt, int id) {
  int ac = 0, blk = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "block") : -1;
  /* (a literal block, which respond_to? never calls, leaves the shape as it is; a `&x` converts x first) */
  const int *av = nt_kind(nt, id) == NK_CallNode && is_respond_to_name(nt_str(nt, id, "name")) &&
                  (blk < 0 || nt_kind(nt, blk) == NK_BlockNode) ? call_args(nt, id, &ac) : NULL;
  NodeKind ak = ac == 2 ? nt_kind(nt, av[1]) : NK_FalseNode;
  return av && (ac == 1 || ac == 2) && (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode) && (ak == NK_TrueNode || ak == NK_FalseNode);
}
/* See analyze_internal.h. */
int respond_to_cells_shape(const NodeTable *nt, int id) {
  int recv = respond_to_literal_shape(nt, id) ? nt_ref(nt, id, "receiver") : -2;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : recv == -1 ? NK_SelfNode : NK_NONE;
  return rk == NK_SelfNode || rk == NK_ConstantReadNode || rk == NK_ConstantPathNode;
}
static int list_self_at(Compiler *c, int id, int *head);
static int list_self_cm_at(Compiler *c, int id, int *head, int *cm);
/* See analyze_internal.h. */
int list_cells_shape(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int ac = 0, call = nt_kind(nt, id) == NK_CallNode, recv = call ? nt_ref(nt, id, "receiver") : -1;
  const char *nm = call ? nt_str(nt, id, "name") : NULL;
  int side = !nm ? 0 : is_singleton_method_list(nm) ? 1 : is_instance_method_list(nm) ? 2 : 0;
  if (!side || nt_ref(nt, id, "block") >= 0) return 0;
  const int *av = call_args(nt, id, &ac);
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE, ak = ac == 1 ? nt_kind(nt, av[0]) : NK_TrueNode;
  /* (a class's or module's own instance-method list on self, written so or receiverless, where self is the class
     a class or module body or a class_eval block runs on: list_recv_static_ci) */
  int cm, self_list = side == 2 && (recv < 0 || rk == NK_SelfNode) && list_self_cm_at(c, id, NULL, &cm);
  /* (an instance-method list folds only in its `(false)` form, emit_class_own_instance_methods) */
  return ac <= 1 && (nt_is_const_ref_kind(rk) || self_list) && (ak == NK_FalseNode || (side == 1 && ak == NK_TrueNode)) ? side : 0;
}
/* Is list id, receiverless or on self, written where self is one class: a statement of a class or module body, or
   of a class_eval block (`class_eval`, `module_eval` and their _exec kin) on the body's self or on a constant, with
   no def, `class << x`, lambda or block that may run with another self between (list_block_keeps_self)? The record asks it before any desugaring gives the list a
   self receiver, and before the classes are known: *head, where given, is the class's constant path or the constant
   the class_eval is called on. */
/* (the builtin class a literal receiver is of: an iterator on it runs a def of its name only in that class, or in
   one every object has) */
static const char *list_literal_class(const NodeTable *nt, int r) {
  switch (r >= 0 ? nt_kind(nt, r) : NK_NONE) {
  case NK_ArrayNode: return "Array";
  case NK_HashNode: return "Hash";
  case NK_RangeNode: return "Range";
  case NK_IntegerNode: return "Integer";
  case NK_StringNode: return "String";
  default: return NULL;
  }
}
/* Can a def of `bn` (def node d) be the method an iterator call of that name runs: one whose receiver is a literal
   of builtin class lc (list_literal_class) runs only a def at the top level or in a body of lc, of a class or
   module above it, or of one every object has */
static int list_def_may_take(const NodeTable *nt, const int *par, int d, const char *lc) {
  if (!lc) return 1;
  /* (a def no statement of the program holds, one a desugar made for a class it builds, a Struct's each: not lc's) */
  if (par[d] < 0) return 0;
  for (int p = par[d], hops = 0; p >= 0 && hops < nt->count; p = par[p], hops++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_SingletonClassNode) return 1;
    if (k != NK_ClassNode && k != NK_ModuleNode) continue;
    int cp = nt_ref(nt, p, "constant_path");
    const char *cn = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
    if (!cn) return 1;
    return sp_streq(cn, lc) || is_object_base_name(cn) || sp_streq(cn, "Kernel") || sp_streq(cn, "Enumerable") ||
           sp_streq(cn, "Comparable") || (sp_streq(lc, "Integer") && sp_streq(cn, "Numeric"));
  }
  return 1;
}
/* Does the block of call `call` (named bn; call -1 and bn NULL for a lambda literal's body) run with the self
   around the call: a builtin iterator's or a Proc maker's call no def of the program's that it may run names
   (list_def_may_take), on a receiver no class builder is, of no name the core rebinds a block's self for
   (is_block_self_call), in a program that defines no method_missing (which could take the call and run the block
   with another self) and hands no Proc as a block (`&blk`) to a call that rebinds its self or to a method of the
   program's? */
static int list_block_keeps_self(const NodeTable *nt, const int *par, int call, const char *bn) {
  int r = call >= 0 ? nt_ref(nt, call, "receiver") : -1;
  const char *rn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL, *lc = list_literal_class(nt, r);
  if (!bn) bn = "lambda";   /* (a lambda literal's body: no call) */
  /* (a builtin iterator's, or the Proc a `proc`, `lambda` or `Proc.new` makes of it, which runs with self wherever
     it is called but by a call that rebinds it, checked below) */
  if (is_block_self_call(rn, bn) || is_class_eval_family(bn) || !(iter_row_named(bn) || is_proc_constructor(bn) || is_proc_new(rn, bn)))
    return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, d) {
    int bk = nt_ref(nt, d, "block"), dr = nt_ref(nt, d, "receiver");
    const char *dn = nt_str(nt, d, "name");
    if (bk < 0 || nt_kind(nt, bk) != NK_BlockArgumentNode || !dn) continue;
    const char *drn = dr >= 0 && nt_kind(nt, dr) == NK_ConstantReadNode ? nt_str(nt, dr, "name") : NULL;
    if (is_block_self_call(drn, dn) || is_class_eval_family(dn)) return 0;
    NT_FOREACH_KIND(nt, NK_DefNode, e) {
      const char *en = nt_str(nt, e, "name");
      if (en && sp_streq(en, dn)) return 0;
    }
  }
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && (is_method_missing_method(dn) || (sp_streq(dn, bn) && list_def_may_take(nt, par, d, lc)))) return 0;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, d) {
    const char *dn = nt_str(nt, d, "name");
    int ac = 0;
    const int *av = dn && is_define_method_name(dn) ? call_args(nt, d, &ac) : NULL;
    if (av && ac >= 1 && (nt_kind(nt, av[0]) != NK_SymbolNode || sp_streq(nt_str(nt, av[0], "value"), bn))) return 0;
  }
  return 1;
}
/* See analyze_internal.h. A Proc maker's block is left out: the Proc can leave the method and be run with
   another self by a way list_block_keeps_self does not follow (a send of instance_exec). */
int an_iter_block_keeps_self(const NodeTable *nt, const int *par, int block) {
  int call = block >= 0 ? par[block] : -1;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != block) return 0;
  const char *bn = nt_str(nt, call, "name");
  return bn && iter_row_named(bn) && list_block_keeps_self(nt, par, call, bn);
}
static int list_self_at(Compiler *c, int id, int *head) {
  int cm = 0;
  return list_self_cm_at(c, id, head, &cm) && !cm;
}
/* ...and one in the body of a class method of that class or module (`def self.m`, a def in `class << self`), whose
   self is the class the method is called on, the class or one below it, or the module (*cm 1), or in a method of
   Module, Class or a module, whose self is the class of the scope (*cm 2) */
static int list_self_cm_at(Compiler *c, int id, int *head, int *cm) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), sdef = 0;
  *cm = 0;
  /* (a self the class_eval marks as its block's, ie_self, is the class: the walk below takes no other block) */
  if (recv >= 0 && (nt_kind(nt, recv) != NK_SelfNode || nt_pass_flag(nt, recv, NT_PF_SCLASS_VALUE))) return 0;
  const int *par = comp_parent_map(c);
  if (!par) return 0;
  for (int p = par[id], hops = 0; p >= 0 && hops < nt->count; p = par[p], hops++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, p, "constant_path");
      if (head) *head = cp;
      if (cp < 0 || !nt_is_const_ref_kind(nt_kind(nt, cp))) return 0;
      if (!sdef) return 1;
      /* (a method of Module, Class or a module: a list on its self runs where self is a class) */
      const char *cn = nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
      *cm = 2;
      return k == NK_ModuleNode ? !cn || !is_object_root(cn) : cn && (sp_streq(cn, "Module") || sp_streq(cn, "Class"));
    }
    /* (the class method's def: on self, or in a `class << self` body) */
    if (k == NK_DefNode && !*cm && !sdef) {
      int dr = nt_ref(nt, p, "receiver");
      if (dr >= 0 && nt_kind(nt, dr) == NK_SelfNode) { *cm = 1; continue; }
      if (dr < 0) { sdef = 1; continue; }
      return 0;
    }
    if (k == NK_SingletonClassNode && sdef) {
      int e = nt_ref(nt, p, "expression");
      if (e < 0 || nt_kind(nt, e) != NK_SelfNode) return 0;
      sdef = 0, *cm = 1;
      continue;
    }
    /* (a lambda's body, as a Proc maker's block: list_block_keeps_self) */
    if (k == NK_LambdaNode && !*cm && !sdef && list_block_keeps_self(nt, par, -1, NULL)) continue;
    if (k == NK_DefNode || k == NK_SingletonClassNode || k == NK_LambdaNode || k == NK_ProgramNode) return 0;
    if (k == NK_BlockNode) {
      int call = par[p];
      const char *bn = call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "block") == p ? nt_str(nt, call, "name") : NULL;
      if (!bn || sdef) return 0;
      int r = nt_ref(nt, call, "receiver");
      /* (a block of a builtin's call that keeps self, an iterator's: the self around the call, list_block_keeps_self;
         around a class method's def, a block may run it where self is another class) */
      if (!is_class_eval_family(bn)) {
        if (*cm || !list_block_keeps_self(nt, par, call, bn)) return 0;
        p = call;
        continue;
      }
      if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) {
        if (head) *head = r;
        return nt_is_const_ref_kind(nt_kind(nt, r));
      }
      p = call;   /* (on self: the self around the call) */
    }
    /* (...and the copy of one that a class has of its own, which no statement holds) */
    if (par[p] < 0) {
      const Scope *s = comp_scope_of(c, id);
      if (!s || !s->is_cmethod || s->class_id < 0) return 0;
      *cm = 2;
      return 1;
    }
  }
  return 0;
}
/* See analyze_internal.h. */
int list_recv_static_ci(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver"), head = -1;
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) return class_recv_static_ci(c, recv);
  return list_self_at(c, id, &head) ? class_recv_static_ci(c, head) : -1;
}
/* See analyze_internal.h. */
int list_cmethod_class(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver"), head = -1, cm = 0;
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) return -1;
  if (!list_self_cm_at(c, id, &head, &cm) || !cm) return -1;
  if (cm == 1) return class_recv_static_ci(c, head);
  const Scope *s = comp_scope_of(c, id);
  return s && s->is_cmethod ? s->class_id : -1;
}
/* See analyze_internal.h. */
int list_module_method(Compiler *c, int id) {
  int cm = 0;
  return list_self_cm_at(c, id, NULL, &cm) && cm == 2;
}
/* See analyze_internal.h. */
int list_chain_shape(const NodeTable *nt, int id) {
  int ac = 0;
  if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0 || !is_chain_method_list(nt_str(nt, id, "name"))) return 0;
  const int *av = call_args(nt, id, &ac);
  if (ac > 1) return 0;
  NodeKind ak = ac == 1 ? nt_kind(nt, av[0]) : NK_TrueNode;
  /* (an object's list takes the flag the run decides too, an_object_methods_all_arg's 2; a class's instance-method list does not) */
  return ak == NK_TrueNode || (!nt_name_has(nt, id, BN_INSTANCE_METHOD_LIST) && ak != NK_FalseNode && ak != NK_NilNode && ak != NK_SplatNode);
}
/* See analyze_internal.h. */
int list_own_class_value(const NodeTable *nt, int id) {
  int ac = 0, r = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
  NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_SelfNode;
  if (rk == NK_SelfNode || nt_is_const_ref_kind(rk) || !is_instance_method_list(nt_str(nt, id, "name")) || nt_ref(nt, id, "block") >= 0) return 0;
  const int *av = call_args(nt, id, &ac);
  return ac == 1 && nt_kind(nt, av[0]) == NK_FalseNode;
}
/* See analyze_internal.h. */
int list_own_object_shape(const NodeTable *nt, int id) {
  int ac = 0;
  const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int vm = nm ? method_list_vis_mask(nm) : 0;
  /* (one visibility's list: methods(false) is the singleton methods alone) */
  if (!nm || nt_ref(nt, id, "block") >= 0 || !is_chain_method_list(nm) || is_instance_method_list(nm) ||
      (vm != 1 << SP_VIS_PUBLIC && vm != 1 << SP_VIS_PRIVATE && vm != 1 << SP_VIS_PROTECTED))
    return 0;
  const int *av = call_args(nt, id, &ac);
  return ac == 1 && (nt_kind(nt, av[0]) == NK_FalseNode || nt_kind(nt, av[0]) == NK_NilNode);
}
/* See analyze_internal.h. */
int capture_cells_shape(const NodeTable *nt, int id) {
  int ac = 0;
  const int *av = nt_kind(nt, id) == NK_CallNode && is_bound_method_maker(nt_str(nt, id, "name")) &&
                  nt_ref(nt, id, "block") < 0 ? call_args(nt, id, &ac) : NULL;
  int recv = av ? nt_ref(nt, id, "receiver") : -1;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  return av && ac == 1 && nt_kind(nt, av[0]) == NK_SymbolNode &&
         (rk == NK_SelfNode || rk == NK_ConstantReadNode || rk == NK_ConstantPathNode);
}
/* See analyze_internal.h. */
int respond_to_missing_defined(Compiler *c) {
  /* (asked once for each state of the tree and the tables: a presence reader asks it for each class it may hold) */
  const NodeTable *nt = c->nt;
  unsigned tgen = comp_table_gen, shape = comp_class_shape_gen();
  if (!c->rtm_memo.ans || c->rtm_memo.count != nt->count || c->rtm_memo.version != nt->version || c->rtm_memo.edits != nt->edits ||
      c->rtm_memo.tgen != tgen || c->rtm_memo.shape != shape || c->rtm_memo.ncls != c->nclasses) {
    int ans = 1 + !an_name_maker_free(c, RESPOND_TO_MISSING_NAME, 0);
    c->rtm_memo.ans = ans; c->rtm_memo.count = nt->count; c->rtm_memo.ncls = c->nclasses; c->rtm_memo.version = nt->version;
    c->rtm_memo.tgen = tgen; c->rtm_memo.shape = shape; c->rtm_memo.edits = nt->edits;
    c->rtm_memo.nodefs = -1;   /* (respond_to_missing_reaches' scan, asked when it is first needed) */
    c->rtm_memo.obj_rtm = -1;
  }
  return c->rtm_memo.ans == 2;
}
/* See analyze_internal.h. */
int respond_to_missing_reaches(Compiler *c, int cls) {
  if (!respond_to_missing_defined(c)) return 0;
  /* (the scan for a maker of the name other than a def, once for each state the memo above keys: a presence
     reader asks for each class it may land on, and the scan walks the whole program) */
  if (c->rtm_memo.nodefs < 0) c->rtm_memo.nodefs = an_name_maker_free(c, RESPOND_TO_MISSING_NAME, NB_NO_DEFS);
  if (cls < 0 || cls >= c->nclasses || !c->rtm_memo.nodefs) return 1;
  if (c->rtm_memo.obj_rtm < 0) {
    int obj = 0;
    for (int s = an_scopes_named_first(c, RESPOND_TO_MISSING_NAME); s >= 0; s = an_scopes_named_next(c, RESPOND_TO_MISSING_NAME, s)) {
      const Scope *m = &c->scopes[s];
      const ClassInfo *k = m->class_id >= 0 ? &c->classes[m->class_id] : NULL;
      if (!m->is_cmethod && (!k || (k->name && is_object_root(k->name)))) { obj = 1; break; }   /* (a top-level def is Object's) */
    }
    c->rtm_memo.obj_rtm = obj;
  }
  if (c->rtm_memo.obj_rtm) return 1;
  return comp_name_responder(c, cls, RESPOND_TO_MISSING_NAME, 0) >= 0;
}
/* See analyze_internal.h. */
int respond_to_missing_answers(Compiler *c, int id, int cls) {
  if (!respond_to_missing_defined(c)) return 0;
  if (id >= 0 && nt_kind(c->nt, id) == NK_CallNode) {
    if (nt_pass_flag(c->nt, id, NT_PF_RTM_OR)) return 0;
    const char *nm = nt_str(c->nt, id, "name");
    if (nm && (is_method_defined_query(nm) || is_instance_method_list(nm) || is_chain_method_list(nm))) return 0;
  }
  return respond_to_missing_reaches(c, cls);
}
/* Do def's parameters hold `...` (a ForwardingParameterNode as keyword_rest)? */
int def_takes_forwarding(const NodeTable *nt, int def) {
  int pn = def >= 0 && nt_kind(nt, def) == NK_DefNode ? nt_ref(nt, def, "parameters") : -1;
  int kr = pn >= 0 ? nt_ref(nt, pn, "keyword_rest") : -1;
  return kr >= 0 && nt_kind(nt, kr) == NK_ForwardingParameterNode;
}

/* ---- --ext-class: the instance methods a host calls by name ----

   A library (--ext-init) exports the module methods --ext-entry names in
   their C signatures. A host that holds an object of the program (an entry
   answered it) has no way to call the object's methods: every call the
   program makes is a direct C call, and the poly dispatch of a boxed
   receiver is a switch the call site owns. --ext-class names the classes
   whose public instance methods the library also exports in a table of
   (name, arity, thunk), read by sp_ext_send and sp_ext_methods
   (ext_emit_method_tables, codegen.c). */

/* A kind a boxed value converts to and from: a builtin kind with a traits
   row, an object of the program, or an array of such objects. */
static int ext_ty_crosses(TyKind t) {
  return ty_traits_of(t) != NULL || ty_is_object(t) || ty_is_ptr_array(t);
}

/* A kind a thunk can check a host's argument against before it unboxes
   it: a scalar the thunk checks itself (ext_thunk_scalar, truthiness), a
   String whose value or handle sp_poly_arg_str_chk checks, a container
   whose sp_poly_as_* answers NULL or raises for a value of another kind,
   an object whose unbox checks the class, or a boxed value. The other
   kinds (Range, Time, Symbol, Regexp, IO, ...) unbox by a plain cast, so
   a method with such a parameter stays out of the table. */
int ext_param_ty_checked(TyKind t) {
  switch (t) {
  case TY_INT: case TY_FLOAT: case TY_BOOL: case TY_STRING: case TY_POLY:
  case TY_INT_ARRAY: case TY_FLOAT_ARRAY: case TY_STR_ARRAY: case TY_POLY_ARRAY:
  case TY_INT_ARRAY_ARRAY: case TY_FLOAT_ARRAY_ARRAY: case TY_STR_ARRAY_ARRAY:
  case TY_SYM_POLY_HASH: case TY_STR_POLY_HASH: case TY_POLY_POLY_HASH:
    return 1;
  default:
    return ty_is_object(t) || ty_is_ptr_array(t);
  }
}

/* Whether the list names a definition of that leaf name: as written
   (`Sub`), or as the last name of a path (`ExtSub::Sub`, `::Sub`); `all`
   names every one. The loose test, for a definition the class table does not
   hold yet (ext_listed_descendant); a class of the table is asked by
   ext_class_listed. */
static int ext_name_listed(const char *name) {
  if (!g_ext_classes || !*g_ext_classes || !name) return 0;
  if (sp_streq(g_ext_classes, "all")) return 1;
  size_t n = strlen(name);
  for (const char *p = g_ext_classes; *p; ) {
    const char *e = strchr(p, ',');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (len == n && !strncmp(p, name, n)) return 1;
    if (len >= n + 2 && !strncmp(p + len - n, name, n) && p[len - n - 1] == ':' && p[len - n - 2] == ':') return 1;
    if (!e) break;
    p = e + 1;
  }
  return 0;
}

/* Whether path (`A::B`, or `::A::B`) is the Ruby path of class k: the
   Ruby leaves of k and of the classes that enclose it, read against the
   segments of path from its end. By the names, not by the table's keys: a
   top-level class named `A__Base` has the key of A::Base. A reopened
   Object's constants are top-level ones. */
static int ext_class_path_is(Compiler *c, int k, const char *path) {
  int obj = comp_core_class(c, CORE_OBJECT);
  if (path[0] == ':' && path[1] == ':') path += 2;
  const char *end = path + strlen(path);
  for (int e = k; ; ) {
    const char *leaf = e >= 0 && e < c->nclasses ? comp_class_ruby_leaf(c, e) : NULL;
    size_t n = leaf ? strlen(leaf) : 0;
    if (!n || (size_t)(end - path) < n || strncmp(end - n, leaf, n) != 0) return 0;
    end -= n;
    e = c->classes[e].enclosing_class;
    if (end == path) return e < 0 || e == obj;
    if (end - path < 2 || end[-1] != ':' || end[-2] != ':' || e < 0 || e == obj) return 0;
    end -= 2;
  }
}

/* Whether one name of the list, item (len bytes), names class k: a path
   (`A::B`) names the class whose Ruby path it is; a name alone names each
   class whose Ruby leaf it is, whatever encloses it (`Sub` for
   ExtSub::Sub). Two classes of one leaf (A::Base and B::Base) are keyed
   by their paths in the table, so a name alone names both: the check of
   the list (analyze_reach.c) refuses it. */
static int ext_item_names(Compiler *c, const char *item, size_t len, int k) {
  char buf[512];
  if (len == 0 || len >= sizeof buf) return 0;
  memcpy(buf, item, len);
  buf[len] = 0;
  if (strstr(buf, "::")) return ext_class_path_is(c, k, buf);
  const char *leaf = comp_class_ruby_leaf(c, k);
  return leaf && sp_streq(leaf, buf);
}

/* Whether the list names class k; `all` names every class. */
static int ext_class_listed(Compiler *c, int k) {
  if (sp_streq(g_ext_classes, "all")) return 1;
  for (const char *p = g_ext_classes; *p; ) {
    const char *e = strchr(p, ',');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (ext_item_names(c, p, len, k)) return 1;
    if (!e) break;
    p = e + 1;
  }
  return 0;
}

/* Whether definition node d is in a builtins/ file, which the parser splices
   ahead of a program that calls one of its methods: the compiler's, not the
   program's */
int ext_def_in_builtins(const NodeTable *nt, int d) {
  return d >= 0 && nt_file_tier(nt, (int)nt_int(nt, d, "node_file", 0)) == SP_LIB_BUILTIN;
}

/* Whether every definition of class ci is in a builtins/ file */
static int ext_class_only_builtins(Compiler *c, const ClassInfo *ci) {
  const NodeTable *nt = c->nt;
  if (!ext_def_in_builtins(nt, ci->def_node)) return 0;
  static const NodeKind kinds[] = { NK_ClassNode, NK_ModuleNode };
  for (int w = 0; w < 2; w++)
    NT_FOREACH_KIND(nt, kinds[w], d) {
      const char *key = class_def_key(c, d);
      if (key && sp_streq(key, ci->name) && !ext_def_in_builtins(nt, d)) return 0;
    }
  return 1;
}

/* Whether class_id is one the list can export: a class or module of the
   program (not a reopened builtin, not a package's native class, not one
   only a builtins/ file defines). A module exports its singleton methods
   only. */
static int ext_class_exportable(Compiler *c, int class_id) {
  if (class_id < 0 || class_id >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[class_id];
  return ci->name && !is_builtin_reopen(ci->name) && !ci->is_native_class &&
         !ext_class_only_builtins(c, ci);
}

/* ...or a builtin the program reopens too: a class whose methods sp_ext_names tells */
int ext_class_of_program(Compiler *c, int class_id) {
  ClassInfo *ci = &c->classes[class_id];
  return ci->name && !ci->is_native_class && !ext_class_only_builtins(c, ci);
}

int ext_item_classes(Compiler *c, const char *item, int *a, int *b) {
  int n = 0;
  *a = *b = -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (!ext_class_exportable(c, k) || !ext_item_names(c, item, strlen(item), k)) continue;
    if (n == 0) *a = k;
    else if (n == 1) *b = k;
    n++;
  }
  return n;
}

int ext_class_exported(Compiler *c, int class_id) {
  if (!g_ext_classes || !*g_ext_classes) return 0;
  return ext_class_exportable(c, class_id) && ext_class_listed(c, class_id);
}

/* The method that the forwarder of scope si stands for, seen from
   class_id: the method of the name it calls. A forwarder of `new` in a
   class with no `self.new` stands for the initialize that the class runs
   (-1 for a class with none), and *is_new says so. -1 for no method, and
   for a scope that is no forwarder. */
int ext_fwd_callee(Compiler *c, int class_id, int si, int *is_new) {
  const Scope *sc = &c->scopes[si];
  const char *orig = ext_fwd_orig(sc->name, NULL, NULL, NULL);
  if (is_new) *is_new = 0;
  if (!orig) return -1;
  if (!sc->is_cmethod) return comp_method_in_chain(c, class_id, orig, NULL);
  int osi = comp_cmethod_in_chain(c, class_id, orig, NULL);
  if (osi >= 0 || !sp_streq(orig, "new")) return osi;
  if (is_new) *is_new = 1;
  return comp_method_in_chain(c, class_id, "initialize", NULL);
}

/* The parameter, of the method that forwarder scope si calls, that takes the forwarder's fixed argument p; NULL for none */
LocalVar *ext_fwd_param_of(Compiler *c, int class_id, int si, int p) {
  int nfixed = 0;
  if (!ext_fwd_orig(c->scopes[si].name, &nfixed, NULL, NULL) || p >= nfixed) return NULL;
  int osi = ext_fwd_callee(c, class_id, si, NULL);
  if (osi < 0) return NULL;
  Scope *os = &c->scopes[osi];
  if (os->def_node < 0 || nt_kind(c->nt, os->def_node) != NK_DefNode) return NULL;
  int ps = nt_ref(c->nt, os->def_node, "parameters");
  int nr = 0, no = 0, np = 0;
  if (ps >= 0) {
    nt_arr(c->nt, ps, "requireds", &nr);
    nt_arr(c->nt, ps, "optionals", &no);
    nt_arr(c->nt, ps, "posts", &np);
  }
  if (np > 0 || p >= nr + no || p >= os->nparams) return NULL;
  return scope_local(os, os->pnames[p]);
}
/* ...where the thunk converts the host's argument to it */
LocalVar *ext_fwd_param_slot(Compiler *c, int class_id, int si, int p) {
  LocalVar *lv = ext_fwd_param_of(c, class_id, si, p);
  return lv && ext_param_ty_checked(lv->type) && !comp_ty_value_obj(c, lv->type) ? lv : NULL;
}

/* Whether the method of scope osi takes a call of n positional arguments,
   or of n or more for `rest`, by the parameters its def writes. osi < 0 is
   a method of no parameter (the `new` of a class with no initialize). A
   method with no def of its own (an attr, a define_method) takes any
   count here. */
static int ext_def_takes(Compiler *c, int osi, int n, int rest) {
  const NodeTable *nt = c->nt;
  int def = osi >= 0 ? c->scopes[osi].def_node : -1;
  if (osi >= 0 && (def < 0 || nt_kind(nt, def) != NK_DefNode)) return 1;
  int ps = def >= 0 ? nt_ref(nt, def, "parameters") : -1;
  int nr = 0, no = 0, np = 0, has_rest = 0;
  if (ps >= 0) {
    nt_arr(nt, ps, "requireds", &nr);
    nt_arr(nt, ps, "optionals", &no);
    nt_arr(nt, ps, "posts", &np);
    has_rest = nt_ref(nt, ps, "rest") >= 0;
  }
  if (rest) return has_rest && n >= nr + np;
  return n >= nr + np && (has_rest || n <= nr + no + np);
}

/* Whether scope si is the method the chain of class_id answers for its
   name, public there, and of a shape the thunk can call: fixed positional
   parameters (no optional, rest, keyword or block parameter, no yield),
   and, when `typed` (after inference; the roots are marked before it),
   each of a kind that crosses, and a result that crosses or is none. */
/* Whether the method of scope si has a shape the thunk calls, seen from
   class_id (the class it is answered for): public there, not initialize,
   fixed positional parameters (no optional, rest, keyword or block
   parameter, no yield). A method with optional, rest or keyword
   parameters, or one that takes a block, is called through its
   forwarders, which have that shape (desugar_ext_forwarders). */
static int ext_method_shape(Compiler *c, int class_id, int si) {
  if (si <= 0 || si >= c->nscopes || class_id < 0 || class_id >= c->nclasses) return 0;
  Scope *sc = &c->scopes[si];
  if (!sc->name || sc->class_id < 0 || is_initialize_name(sc->name)) return 0;
  /* a hidden copy (a prepend's or an include's behind its version cell,
     Scope.shadow) is answered through the entry of its name, the guard
     the table answers by that name (ENTRY_TABLE) or an open history's
     (ENTRY_NAMED), which is the row (#12224): the copy's own name is the
     compiler's. A dispatch entry (ENTRY_DISPATCH) answers no name. */
  if (sc->replaced || sc->shadow || sc->entry == ENTRY_DISPATCH) return 0;
  /* a forwarder stands for the method it calls: that method is public,
     and the class answers the one the forwarder was written beside. A
     forwarder of `new` names its class in the call: the class answers the
     one written in its own body, not the copy of one of a class above it
     (is_cmethod_copy). The forwarder has the counts of the initialize of
     a class; with an initialize of a module, the class has no row. */
  const char *vis_name = ext_fwd_orig(sc->name, NULL, NULL, NULL);
  if (vis_name) {
    int is_new = 0, osi = ext_fwd_callee(c, class_id, si, &is_new);
    if (is_new) {
      if (sc->is_cmethod_copy || sc->class_id != class_id) return 0;
      if (osi >= 0 && (c->scopes[osi].origin_module_ci > 0 || c->scopes[osi].class_id < 0 ||
                       comp_class_is_module(c, &c->classes[c->scopes[osi].class_id])))
        return 0;
    }
    else if (osi < 0 || c->scopes[osi].class_id != sc->class_id) return 0;
    /* the forwarders are written from the defs of the source, before the
       classes are known; the method the class answers says here whether
       it takes the count */
    int nfixed = 0, rest = 0;
    ext_fwd_orig(sc->name, &nfixed, &rest, NULL);
    if (!ext_def_takes(c, osi, nfixed, rest)) return 0;
  }
  else vis_name = sc->name;
  if (sc->is_cmethod) {
    int at = -1;
    if (comp_cmethod_vis_declared(c, class_id, vis_name, &at) != SP_VIS_PUBLIC) return 0;
  }
  else {
    if (comp_class_is_module(c, &c->classes[class_id])) return 0;   /* no instance */
    if (comp_method_vis_in_chain(c, class_id, vis_name) != SP_VIS_PUBLIC) return 0;
  }
  /* the keywords: what the parameter list of the def declares
     (callee_declares_kwargs reads it; the scope counts a required keyword
     with its positional parameters). A method with a keyword parameter is
     called through its forwarders of the keywords, and so is one that
     refuses keywords (`**nil`): its forwarder refuses those of a host. */
  if (sc->rest_idx >= 0 || sc->kwrest_idx >= 0 || sc->nrequired != sc->nparams || callee_declares_kwargs(c, sc) ||
      scope_refuses_keywords(c, sc) || (sc->blk_param && sc->blk_param[0]) || sc->yields)
    return 0;
  /* a default before a required parameter (`def f(x = 1, y)`) keeps
     nrequired at nparams: the defaults themselves say */
  for (int p = 0; sc->pdefault && p < sc->nparams; p++)
    if (sc->pdefault[p] >= 0) return 0;
  return 1;
}

int ext_method_exported(Compiler *c, int class_id, int si, int typed) {
  if (!ext_method_shape(c, class_id, si)) return 0;
  Scope *sc = &c->scopes[si];
  /* the one the class (or module) answers by name: its own, or an ancestor's */
  if (sc->is_cmethod ? comp_cmethod_in_chain(c, class_id, sc->name, NULL) != si
                     : comp_method_in_chain(c, class_id, sc->name, NULL) != si)
    return 0;
  if (!typed) return 1;
  for (int p = 0; p < sc->nparams; p++) {
    LocalVar *lv = scope_local(sc, sc->pnames[p]);
    if (!lv || !ext_param_ty_checked(lv->type)) return 0;
  }
  /* a forwarder of `new` answers an object of the class. The name of the
     class in its call can mean another class: a constant of that name
     inside the class */
  int is_new = 0;
  ext_fwd_callee(c, class_id, si, &is_new);
  if (is_new && !(ty_is_object(sc->ret) && ty_object_class(sc->ret) == class_id)) return 0;
  if (!ty_is_nil_or_void(sc->ret) && !ext_ty_crosses(sc->ret)) return 0;
  return 1;
}

/* The last name of a constant reference (`Base`, `ExtSub::Base`); NULL for
   another expression. */
static const char *ext_const_leaf(const NodeTable *nt, int id) {
  if (id < 0) return NULL;
  NodeKind k = nt_kind(nt, id);
  return nt_is_const_ref_kind(k) ? nt_str(nt, id, "name") : NULL;
}

/* The class definition of the source whose constant name is `name`; -1
   for none. */
static int ext_class_def_named(const NodeTable *nt, const char *name) {
  int found = -1;
  NT_FOREACH_KIND(nt, NK_ClassNode, d) {
    const char *cn = found < 0 ? class_def_name(nt, d) : NULL;
    if (cn && sp_streq(cn, name)) found = d;
  }
  return found;
}

/* Whether the source defines a class the list names under a class named
   `name`: by the superclass names the definitions write, since the classes
   defined after the method asked about are not in the table yet when a
   define_method in its body is elaborated. */
static int ext_listed_descendant(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  int found = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, d) {
    const char *cn = found ? NULL : class_def_key(c, d);
    if (!cn || sp_streq(cn, name) || !ext_name_listed(cn)) continue;
    const char *sup = ext_const_leaf(nt, class_def_super(nt, d));
    for (int h = 0; sup && !found && h < 64; h++) {
      if (sp_streq(sup, name)) found = 1;
      else {
        int next = ext_class_def_named(nt, sup);
        sup = next >= 0 ? ext_const_leaf(nt, class_def_super(nt, next)) : NULL;
      }
    }
  }
  return found;
}

/* Whether the list names the class definition of that key, or a class
   under it: the definitions whose methods a table can hold. */
int ext_class_def_wanted(Compiler *c, const char *key) {
  if (!g_ext_classes || !*g_ext_classes || !key) return 0;
  return ext_name_listed(key) || ext_listed_descendant(c, key);
}

/* The module definitions one question of ext_mixin_def_wanted has reached:
   each one is followed once, so a ring of includes ends. */
typedef struct { int *defs; int n, cap; } ExtMixinSeen;

/* The definition d takes a module the question follows. Answers 1 when d
   is a definition a table can hold. A module that is not one joins the
   definitions to follow. */
static int ext_mixin_taken_by(Compiler *c, ExtMixinSeen *seen, int d) {
  const char *key = class_def_key(c, d);
  if (key && ext_class_def_wanted(c, key)) return 1;
  if (nt_kind(c->nt, d) != NK_ModuleNode) return 0;
  for (int i = 0; i < seen->n; i++) if (seen->defs[i] == d) return 0;
  SP_VEC_ENSURE(seen->defs, seen->cap, seen->n + 1, 8);
  seen->defs[seen->n++] = d;
  return 0;
}

/* The statements of one body: owner is the class or module definition of
   the body, or -1 for the top level of a file. `include M` and `prepend M`
   of the leaf name mix the module into the owner. With a constant as the
   receiver (`C.include(M)`), they mix it into the definitions of that leaf
   name. Answers 1 when one of them is a definition a table can hold. */
static int ext_mixin_in_body(Compiler *c, ExtMixinSeen *seen, int body, int owner, const char *leaf) {
  const NodeTable *nt = c->nt;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  int n = 0;
  const int *st = nt_arr(nt, body, "body", &n);
  for (int k = 0; k < n; k++) {
    if (nt_kind(nt, st[k]) != NK_CallNode) continue;
    const char *nm = nt_str(nt, st[k], "name");
    if (!nm || (!sp_streq(nm, "include") && !sp_streq(nm, "prepend"))) continue;
    int args = nt_ref(nt, st[k], "arguments"), na = 0, mixes = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &na) : NULL;
    for (int a = 0; a < na && !mixes; a++) {
      const char *al = ext_const_leaf(nt, av[a]);
      mixes = al && sp_streq(al, leaf);
    }
    if (!mixes) continue;
    int recv = nt_ref(nt, st[k], "receiver");
    if (recv < 0) {
      if (owner >= 0 && ext_mixin_taken_by(c, seen, owner)) return 1;
      continue;
    }
    const char *rl = ext_const_leaf(nt, recv);
    if (!rl) continue;
    static const NodeKind kinds[] = { NK_ClassNode, NK_ModuleNode };
    for (int w = 0; w < 2; w++) {
      int found = 0;
      NT_FOREACH_KIND(nt, kinds[w], e) {
        const char *el = found ? NULL : ext_const_leaf(nt, class_def_path(nt, e));
        if (el && sp_streq(el, rl)) found = ext_mixin_taken_by(c, seen, e);
      }
      if (found) return 1;
    }
  }
  return 0;
}

/* Whether the module definition def is mixed into a definition a table can
   hold: a definition that is wanted itself (ext_class_def_wanted), or a
   module mixed into one in turn. The mix is an `include M` or a
   `prepend M` of the leaf name of the module, as a statement of a class
   body, of a module body or of the top level of a file. The table of the
   class holds the methods of the module, so its defs get their forwarders
   too. By the names the source writes, as ext_listed_descendant reads
   them: two modules of one leaf name are not told apart, and the answer
   is then yes for both. */
int ext_mixin_def_wanted(Compiler *c, int def) {
  const NodeTable *nt = c->nt;
  if (!g_ext_classes || !*g_ext_classes || def < 0 || nt_kind(nt, def) != NK_ModuleNode) return 0;
  ExtMixinSeen seen = { 0 };
  int found = 0;
  if (ext_mixin_taken_by(c, &seen, def)) return 1;   /* wanted itself */
  for (int i = 0; i < seen.n && !found; i++) {
    const char *leaf = ext_const_leaf(nt, class_def_path(nt, seen.defs[i]));
    if (!leaf) continue;
    static const NodeKind kinds[] = { NK_ClassNode, NK_ModuleNode };
    for (int w = 0; w < 2 && !found; w++) {
      NT_FOREACH_KIND(nt, kinds[w], d) {
        if (!found) found = ext_mixin_in_body(c, &seen, class_def_body(nt, d), d, leaf);
      }
    }
    NT_FOREACH_KIND(nt, NK_ProgramNode, pg) {
      if (!found) found = ext_mixin_in_body(c, &seen, nt_ref(nt, pg, "statements"), -1, leaf);
    }
  }
  free(seen.defs);
  return found;
}

/* A forwarder of desugar_ext_forwarders is named
   `spinel_ext_fwd__<n>__<name>` (n fixed arguments) or
   `spinel_ext_fwdr__<n>__<name>` (n fixed arguments, then the rest in an
   Array). A `k` after them (`fwdk`, `fwdrk`) is a parameter that holds
   the keywords of the call in a Hash (ext_fwd_kw). A `b` before the `__`
   (`fwdb`, `fwdrb`, `fwdkb`) is a last parameter that holds the block.
   Answers <name> with n in *nfixed, the rest flag in *rest and the block
   flag in *block, or NULL for another name. */
const char *ext_fwd_orig(const char *name, int *nfixed, int *rest, int *block) {
  if (!name || strncmp(name, "spinel_ext_fwd", 14)) return NULL;
  const char *p = name + 14;
  int r = *p == 'r';
  if (r) p++;
  if (*p == 'k') p++;
  int b = *p == 'b';
  if (b) p++;
  if (p[0] != '_' || p[1] != '_') return NULL;
  p += 2;
  int n = 0;
  if (*p < '0' || *p > '9') return NULL;
  while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0');
  if (p[0] != '_' || p[1] != '_' || !p[2]) return NULL;
  if (nfixed) *nfixed = n;
  if (rest) *rest = r;
  if (block) *block = b;
  return p + 2;
}

/* Whether the forwarder of the name has the parameter of the keywords. */
int ext_fwd_kw(const char *name) {
  if (!ext_fwd_orig(name, NULL, NULL, NULL)) return 0;
  const char *p = name + 14;
  if (*p == 'r') p++;
  return *p == 'k';
}

/* Whether a host can call the method of scope si by name, so that it runs
   though nothing in the program names it: its shape is one the thunk
   calls, and the list names its class or a class under it. */
int ext_scope_host_callable(Compiler *c, int si) {
  if (!g_ext_classes || !*g_ext_classes || si <= 0 || si >= c->nscopes) return 0;
  Scope *sc = &c->scopes[si];
  if (sc->class_id < 0 || !ext_method_shape(c, sc->class_id, si)) return 0;
  if (ext_class_exported(c, sc->class_id)) return 1;
  const char *cn = elab_class_walk_name(c, sc->class_id);
  return cn && ext_listed_descendant(c, cn);
}

static void md_ix_free(const NodeTable *nt);

void analyze_util_caches_free(Compiler *c) {
  if (!c) return;
  if (c->an_util) {
    AnUtilCaches *au = c->an_util;
    free(au->encl.head); free(au->encl.next);
    anh_free(&au->al.names);
    free(au->ba.ids);
    anh_free(&au->lzw.names);
    for (int i = 0; i < au->cwtv.memo.n; i++) free((char *)au->cwtv.memo.key[i]);
    anh_free(&au->cwtv.memo);
    free(au->cwtv.ans);
    for (int i = 0; i < au->cvt.memo.n; i++) free((char *)au->cvt.memo.key[i]);
    anh_free(&au->cvt.memo);
    free(au->cvt.ans);
    free(au->yci.ans); free(au->yci.recv); free(au->yci.stamp); free(au->yci.dep); free(au->yci.ndep); free(au->yci.pool.v);
    free(au->bpm.pool.v);
    free(au->nkr.keep);
    for (int i = 0; i < au->udm.n; i++) free(au->udm.names[i]);
    free(au->udm.names); free(au->udm.ans); free(au->udm.next); free(au->udm.head);
    sp_strset_free_owned(&au->udm.defined_set);
    sp_strset_free_owned(&au->udm.aliased_set);
    free(au->bpcc.ans); free(au->bpcc.stamp); free(au->bpcc.pstamp);
    free(au->bpcc.pgen); free(au->bpcc.pser); free(au->bpcc.plow);
    free(au->bpcc.dep); free(au->bpcc.depn);
    free(au->iofc.ids);
    si_facts_free(&au->si);
    free(au->cm_selfcls);
    free(au);
    c->an_util = NULL;
  }
  if (g_cn_nt == c->nt) {
    anh_free(&g_cn_names); memset(&g_cn_names, 0, sizeof g_cn_names); g_cn_names_gen++;
    free(g_cn_first); free(g_cn_next); free(g_cn_prev); free(g_cn_last); free(g_cn_bucket);
    g_cn_first = g_cn_next = g_cn_prev = g_cn_last = g_cn_bucket = NULL;
    g_cn_cap = 0; g_cn_nt = NULL; g_cn_ver = 0;
    g_cn_cnt = -1;
  }
  if (g_lw.nt == c->nt) lw_free();
  if (g_cgl_c == c) const_get_leaves_end();
  md_ix_free(c->nt);
}

int parse_md_guard(const NodeTable *nt, int st, MdGuardInfo *out) {
  if (!nt || st < 0) return 0;
  NodeKind sk = nt_kind(nt, st);
  if (!nt_is_cond_kind(sk)) return 0;
  int negated = (sk == NK_UnlessNode);
  int p = nt_ref(nt, st, "predicate");
  int has_bang = 0;
  for (int depth = 0; p >= 0 && depth < 16; depth++) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ParenthesesNode) {
      int body = nt_ref(nt, p, "body"), bn = 0;
      const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
      if (bn != 1) return 0;
      p = bb[0];
      continue;
    }
    if (pk == NK_CallNode && nt_ref(nt, p, "block") < 0 && !nt_safe_nav(nt, p)) {
      const char *nm = nt_str(nt, p, "name");
      int ac = 0;
      nt_call_args(nt, p, &ac);
      int pr = nt_ref(nt, p, "receiver");
      if (nm && sp_streq(nm, "!") && ac == 0 && pr >= 0) {
        negated = !negated;
        has_bang = 1;
        p = pr;
        continue;
      }
    }
    break;
  }
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "block") >= 0 || nt_safe_nav(nt, p)) return 0;
  const char *pn = nt_str(nt, p, "name");
  int mask = pn ? method_defined_vis_mask(pn) : 0;
  if (!mask) return 0;
  int pr = nt_ref(nt, p, "receiver");
  if (pr >= 0) {
    NodeKind rk = nt_kind(nt, pr);
    if (rk != NK_SelfNode && !nt_is_const_ref_kind(rk)) return 0;
  }
  int an = 0;
  const int *av = nt_call_args(nt, p, &an);
  if ((an != 1 && an != 2) || !av) return 0;
  const char *m = vis_arg_name(nt, av[0]);
  if (!m) return 0;
  int inherit = 1;
  if (an == 2) {
    NodeKind ik = nt_kind(nt, av[1]);
    if (ik == NK_FalseNode || ik == NK_NilNode) inherit = 0;
    else if (ik != NK_TrueNode) return 0;
  }
  int arm = nt_ref(nt, st, "statements");
  if (arm >= 0 && nt_kind(nt, arm) != NK_StatementsNode) return 0;
  int ec = nt_ref(nt, st, sk == NK_UnlessNode ? "else_clause" : "subsequent");
  if (ec >= 0) {
    NodeKind ek = nt_kind(nt, ec);
    if (ek == NK_ElseNode) {
      int eb = nt_ref(nt, ec, "statements");
      if (eb >= 0 && nt_kind(nt, eb) != NK_StatementsNode) return 0;
    } else if (!(sk == NK_IfNode && ek == NK_IfNode)) {
      return 0;
    }
  }
  if (out) {
    out->negated = negated;
    out->has_bang = has_bang;
    out->pred_call = p;
    out->recv = pr;
    out->pred = pn;
    out->method = m;
    out->mask = mask;
    out->inherit = inherit;
    out->then_body = arm;
    out->else_clause = ec;
  }
  return 1;
}

static int md_deferred_owner(const NodeTable *nt, const int *par, int n) {
  int outer = -1, root = n;
  for (int a = par[n]; a >= 0; a = par[a]) {
    root = a;
    NodeKind k = nt_kind(nt, a);
    if (k == NK_DefNode || k == NK_LambdaNode || k == NK_PostExecutionNode) {
      outer = a;
      continue;
    }
    if (k == NK_BlockNode && par[a] >= 0 && nt_ref(nt, par[a], "block") == a) {
      int call = par[a];
      if (nt_kind(nt, call) == NK_CallNode && class_def_is_record_call(nt, call)) continue;
      if (nt_kind(nt, call) == NK_CallNode) {
        const char *cn = nt_str(nt, call, "name");
        int cr = nt_ref(nt, call, "receiver");
        const char *crn = cr >= 0 && nt_kind(nt, cr) == NK_ConstantReadNode ? nt_str(nt, cr, "name") : NULL;
        if (cn && sp_streq(cn, "new") && crn && (sp_streq(crn, "Class") || sp_streq(crn, "Module"))) continue;
        if (cn && (sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval")) &&
            (cr < 0 || nt_kind(nt, cr) == NK_SelfNode ||
             (nt_is_const_ref_kind(nt_kind(nt, cr)) && !is_class_const(nt, cr))))
          continue;
      }
      outer = call;
    }
  }
  return nt_kind(nt, root) == NK_ProgramNode ? outer : -1;
}

static int md_in_deferred_body_before(Compiler *c, const NodeTable *nt, const int *par, int n, LoadPoint before_p) {
  int outer = md_deferred_owner(nt, par, n);
  if (outer < 0) return elab_node_in_unentered_deferred_file(c, n);
  /* A def, lambda, or block call whose own statement is strictly after
     `before_p` cannot have executed before the guard at `before_p`. */
  if (before_p.region >= 0 && nt_kind(nt, outer) != NK_PostExecutionNode) {
    LoadPoint op = elab_point_of(c, outer);
    if (op.region < 0 && elab_walk_strictly_after(c, outer, before_p)) return 0;
    if (op.region >= 0 && elab_cmp(op, before_p) == PROG_AFTER) return 0;
  }
  return 1;
}

static int md_arg_may_match(const NodeTable *nt, int arg, const char *m, const char *base, const char *pred) {
  int ec = 0;
  const int *el = nt_kind(nt, arg) == NK_ArrayNode ? nt_arr(nt, arg, "elements", &ec) : NULL;
  for (int e = 0; e < (el ? ec : 1); e++) {
    int item = el ? el[e] : arg;
    NodeKind ik = nt_kind(nt, item);
    if (ik == NK_DefNode) {
      const char *dn = nt_str(nt, item, "name");
      if (dn && ((nt_ref(nt, item, "receiver") < 0 && sp_streq(dn, m)) || (pred && sp_streq(dn, pred)))) return 1;
      continue;
    }
    const char *nm = ik == NK_SymbolNode ? nt_str(nt, item, "value")
                   : ik == NK_StringNode ? nt_str(nt, item, "content") : NULL;
    if (!nm) return 1; /* non-literal or splat: may name target at runtime */
    if (sp_streq(nm, m) || (base && sp_streq(nm, base)) || (pred && sp_streq(nm, pred))) return 1;
  }
  return 0;
}

/* Is argument node `a` one no Module can be: a String, Symbol, number, nil or Boolean literal, an interpolation, an
   Array or Hash literal, or the String a `to_s`, `to_str` or `inspect` answers? A mixin call given only such is a
   String's own prepend (`@buf.prepend(v.to_s)`), which mixes nothing into any class. */
static int md_arg_no_module(const NodeTable *nt, int a) {
  switch (nt_kind(nt, a)) {
  case NK_StringNode: case NK_InterpolatedStringNode: case NK_XStringNode: case NK_InterpolatedXStringNode:
  case NK_SymbolNode: case NK_InterpolatedSymbolNode: case NK_IntegerNode: case NK_FloatNode:
  case NK_RationalNode: case NK_ImaginaryNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
  case NK_ArrayNode: case NK_HashNode: case NK_RegularExpressionNode: case NK_InterpolatedRegularExpressionNode:
    return 1;
  case NK_CallNode: {
    const char *n = nt_str(nt, a, "name");
    int args = nt_ref(nt, a, "arguments");
    return n && args < 0 && nt_ref(nt, a, "receiver") >= 0 &&
           (sp_streq(n, "to_s") || sp_streq(n, "to_str") || sp_streq(n, "inspect"));
  }
  default:
    return 0;
  }
}
static int md_mutator_may_hit(const NodeTable *nt, const char *cn, const int *av, int ac,
                              const char *m, const char *base, const char *pred) {
  if (!cn) return 0;
  /* (not a call given keywords only, `Broadcasts.prepend(stream: …)`: include, extend and prepend take modules;
     nor one given no argument a Module can be, a String's prepend, md_arg_no_module) */
  if (is_mixin_call(cn)) {
    if (ac == 1 && nt_kind(nt, av[0]) == NK_KeywordHashNode) return 0;
    int any = 0;
    for (int i = 0; i < ac && !any; i++) any = !md_arg_no_module(nt, av[i]);
    return any;
  }
  if (sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval") || sp_streq(cn, "instance_eval") ||
      sp_streq(cn, "class_exec") || sp_streq(cn, "module_exec") || sp_streq(cn, "instance_exec"))
    return ac > 0;
  if (sp_streq(cn, "define_singleton_method"))
    return pred && ac >= 1 && md_arg_may_match(nt, av[0], pred, NULL, NULL);
  if (is_define_method_name(cn) || is_alias_method_name(cn))
    return ac >= 1 && md_arg_may_match(nt, av[0], m, NULL, pred);
  if (sp_streq(cn, "remove_method") || sp_streq(cn, "undef_method")) {
    for (int i = 0; i < ac; i++)
      if (md_arg_may_match(nt, av[i], m, NULL, pred)) return 1;
    return 0;
  }
  if (visibility_of_name(cn) > 0) {
    for (int i = 0; i < ac; i++)
      if (md_arg_may_match(nt, av[i], m, NULL, pred)) return 1;
    return 0;
  }
  if (is_attr_name(cn)) {
    for (int i = 0; i < ac; i++)
      if (md_arg_may_match(nt, av[i], m, base, pred)) return 1;
    return 0;
  }
  return 0;
}

/* Can an interpolated String or Symbol `node` produce `cand` at runtime?
   Checks that `cand` contains every literal StringNode part in order, with
   a leading literal anchored at index 0 and a trailing literal at the end
   (e.g. `"#{name}="` cannot match any mutator or send-family name). */
int md_interp_can_be(const NodeTable *nt, int node, const char *cand) {
  int pn = 0;
  const int *parts = nt_arr(nt, node, "parts", &pn);
  size_t cl = strlen(cand), pos = 0;
  if (pn == 0) return cl == 0;
  if (!parts) return 1;
  for (int i = 0; i < pn; i++) {
    if (nt_kind(nt, parts[i]) != NK_StringNode) continue;
    const char *s = nt_str(nt, parts[i], "content");
    if (!s) return 1;
    size_t sl = strlen(s);
    if (pn == 1) return sp_streq(s, cand);
    if (i == 0) {
      if (sl > cl || strncmp(cand, s, sl) != 0) return 0;
      pos = sl;
    } else if (i == pn - 1) {
      if (sl > cl - pos || strcmp(cand + cl - sl, s) != 0) return 0;
      pos = cl;
    } else {
      const char *f = strstr(cand + pos, s);
      if (!f) return 0;
      pos = (size_t)(f - cand) + sl;
    }
  }
  return 1;
}

static int md_interp_send_may_hit(const NodeTable *nt, int arg0, const int *rest, int nrest,
                                  int has_blk_arg, const char *m, const char *base, const char *pred) {
  static const char *const cands[] = {
    "send", "__send__", "public_send",
    "include", "extend", "prepend",
    "class_eval", "module_eval", "instance_eval",
    "class_exec", "module_exec", "instance_exec",
    "define_method", "define_singleton_method", "alias_method",
    "remove_method", "undef_method",
    "public", "private", "protected", "module_function",
    "attr", "attr_reader", "attr_writer", "attr_accessor",
    NULL
  };
  for (int i = 0; cands[i]; i++) {
    if (!md_interp_can_be(nt, arg0, cands[i])) continue;
    if (is_send_family(cands[i])) return 1;
    if (has_blk_arg && is_eval_exec_family(cands[i])) return 1;
    if (md_mutator_may_hit(nt, cands[i], rest, nrest, m, base, pred)) return 1;
  }
  return 0;
}

/* The last segment of a class name (`Net::Protocol` is `Protocol`). */
static const char *md_leaf(const char *n) {
  const char *s = n ? strrchr(n, ':') : NULL;
  return s ? s + 1 : n;
}

static int md_core_name(const char *n) {
  return core_class_ancestors(n) || is_builtin_reopen_name(n);
}

/* What the guard walks ask of the whole program's constant names, made once
   for the node table as it stands. */
typedef struct { int def, next; char *key; } MdMm;   /* (key: "name@Class") */
typedef struct { int node, next; } MdLink;           /* (next: an index + 1) */
/* (one walk of the sites: the names a site that may run before a guard calls) */
typedef struct { LoadPoint before; int no_obj, unnamed; SpStrIntMap called; } MdWalk;
typedef struct {
  const NodeTable *nt;
  int count, rebound_all, rebound_run, reflect, mm_made, mm_n;   /* (rebound_run: rebound_all by a const_set alone) */
  unsigned version;
  unsigned long edits;
  SpStrIntMap rebound;   /* names bound other than by a class header */
  SpStrIntMap header;    /* leaf -> -1 cannot be told, 1 no superclass written, else superclass node + 2 */
  SpStrIntMap named;     /* names read other than as a header's own path */
  SpStrIntMap mm_head;   /* class leaf -> its first entry in mm, + 1 */
  MdMm *mm;
  /* the sites that may make an object of a class, or of one below it, by the class's leaf name; the reflective lookups
     and the names whose chain cannot be told reach any class; the include calls, by module */
  int reach_made, link_n, link_cap, any_class, any_name, at_exit_made, at_exit, walk_n, walk_cap;
  MdLink *link;
  SpStrIntMap reach, includes;
  MdWalk *walk;
} MdIdx;

static int md_const_same_name_alias(const NodeTable *nt, int w, const char *n);

static void md_idx_rebound(MdIdx *x, const NodeTable *nt) {
  static const NodeKind named[] = {
    NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
    NK_ConstantOperatorWriteNode
  };
  static const NodeKind pathed[] = {
    NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
    NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode
  };
  for (size_t i = 0; i < sizeof named / sizeof *named; i++)
    NT_FOREACH_KIND(nt, named[i], w) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn) x->rebound_all = 1;
      else if (!md_const_same_name_alias(nt, w, wn)) sp_strint_put_ref(&x->rebound, wn, 1, 64);
    }
  for (size_t i = 0; i < sizeof pathed / sizeof *pathed; i++)
    NT_FOREACH_KIND(nt, pathed[i], w) {
      int t = nt_ref(nt, w, "target");
      const char *wn = t >= 0 ? nt_str(nt, t, "name") : NULL;
      if (!wn) x->rebound_all = 1;
      else sp_strint_put_ref(&x->rebound, wn, 1, 64);
    }
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !sp_streq(cn, "const_set") || x->rebound_all) continue;
    int ac = 0;
    const int *av = nt_call_args(nt, call, &ac);
    NodeKind ak = ac >= 1 ? nt_kind(nt, av[0]) : NK_NONE;
    /* (a literal name, or a splat that may hold one, is counted for every question) */
    if (ak == NK_SymbolNode || ak == NK_StringNode || ak == NK_SplatNode || ac < 1) { x->rebound_all = 1; x->rebound_run = 0; }
    else x->rebound_run = 1;
  }
  if (x->rebound_run) x->rebound_all = 1;
}

static MdIdx *md_idx(const NodeTable *nt) {
  static MdIdx x;
  if (x.nt == nt && x.count == nt->count && x.version == nt->version && x.edits == nt->edits) return &x;
  for (int i = 0; i < x.mm_n; i++) free(x.mm[i].key);
  free(x.mm);
  free(x.link);
  for (int i = 0; i < x.walk_n; i++) sp_strint_free_refs(&x.walk[i].called);
  free(x.walk);
  sp_strint_free_refs(&x.reach);
  sp_strint_free_refs(&x.includes);
  sp_strint_free_refs(&x.rebound);
  sp_strint_free_refs(&x.header);
  sp_strint_free_refs(&x.named);
  sp_strint_free_refs(&x.mm_head);
  memset(&x, 0, sizeof x);
  x.nt = nt; x.count = nt->count; x.version = nt->version; x.edits = nt->edits;
  md_idx_rebound(&x, nt);
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    int cp = class_def_path(nt, k);
    const char *kn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (!kn) continue;
    int v = sp_strint_get(&x.header, kn, 0), sup = nt_ref(nt, k, "superclass");
    if (v < 0) continue;
    if (sup < 0) {
      if (!v) sp_strint_put_ref(&x.header, kn, 1, 64);
      continue;
    }
    const char *sn = nt_is_const_ref_kind(nt_kind(nt, sup)) ? nt_str(nt, sup, "name") : NULL;
    if (!sn || (v > 1 && !sp_streq(nt_str(nt, v - 2, "name"), sn))) sp_strint_put_ref(&x.header, kn, -1, 64);
    else sp_strint_put_ref(&x.header, kn, sup + 2, 64);
  }
  return &x;
}

/* Is write w `X = A::X` (`X = X` under a module too): the name bound to a
   constant read of the same leaf name, whose class the headers of that
   leaf, which md_header_super reads all of, spell? Active Support's
   `HashWithIndifferentAccess = ActiveSupport::HashWithIndifferentAccess`
   binds the class its header makes under a second name, no other class. */
static int md_const_same_name_alias(const NodeTable *nt, int w, const char *n) {
  if (nt_kind(nt, w) != NK_ConstantWriteNode) return 0;
  int v = nt_ref(nt, w, "value");
  if (v < 0 || !nt_is_const_ref_kind(nt_kind(nt, v))) return 0;
  const char *vn = nt_str(nt, v, "name");
  return vn && sp_streq(vn, n);
}

/* Does the program bind a constant leaf-named `n` other than by a class
   header (`X = …`, `A::X ||= …`; not `X = A::X`, md_const_same_name_alias),
   or call const_set, so that the name may stand for another class than the
   header that spells it? */
static int md_const_rebound(const NodeTable *nt, const char *n) {
  const MdIdx *x = md_idx(nt);
  return x->rebound_all || sp_strint_get(&x->rebound, n, 0);
}
/* ...asked for a question on a builtin class (core): a const_set of a name the run gives does not count, as it
   raises at the call where the name is a constant already or one a class header of the program spells, so no such
   header opens a builtin class through it. */
static int md_const_rebound_for(const NodeTable *nt, const char *n, int core) {
  const MdIdx *x = md_idx(nt);
  return (x->rebound_all && !(core && x->rebound_run)) || sp_strint_get(&x->rebound, n, 0);
}

/* The superclass leaf the program's class headers give class `cur`, in
   *next (NULL: none written, Object's chain). 1 where a header names
   it, 0 where none does, -1 where it cannot be told: a constant bound
   otherwise, a superclass no constant names, headers that disagree. */
static int md_header_super_for(const NodeTable *nt, const char *cur, const char **next, int core) {
  *next = NULL;
  if (md_const_rebound_for(nt, cur, core)) return -1;
  int v = sp_strint_get(&md_idx(nt)->header, cur, 0);
  if (v > 1) *next = nt_str(nt, v - 2, "name");
  return v > 1 ? 1 : v;
}
static int md_header_super(const NodeTable *nt, const char *cur, const char **next) {
  return md_header_super_for(nt, cur, next, 0);
}

/* May the program's class leaf-named `cname` be class `tname` or one of
   its superclasses?  1 where the chain cannot be told. The program's
   headers are read first, so a class of its own that shares a core
   class's name (`N::Time < Base`) is followed; a name no header gives is
   a core class's, whose superclasses are core classes. core: tname is a
   builtin class (md_const_rebound_for). */
static int md_class_may_be_super(const NodeTable *nt, const char *tname,
                                 const char *cname, int core) {
  const char *cur = md_leaf(tname);
  for (int depth = 0; cur && depth < 64; depth++) {
    if (sp_streq(cur, cname)) return 1;
    const char *next;
    int h = md_header_super_for(nt, cur, &next, core);
    if (h < 0) return 1;
    if (h == 0) return !md_core_name(cur);
    if (!next) return 0;
    cur = next;
  }
  return 1;
}

/* A receiverless (or self) call written straight in a `def self.x` or
   `def C.x` of the body of class C, no block between (a block's self can
   be rebound), runs with self C or a subclass of C: what it defines
   lands there. C's leaf name; NULL where that is not so, or where the
   name may stand for another class (md_const_rebound). */
static const char *md_singleton_def_class(const NodeTable *nt,
                                          const int *par, int call, int core) {
  int r = nt_ref(nt, call, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return NULL;
  int a = par[call];
  for (; a >= 0 && nt_kind(nt, a) != NK_DefNode; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (nt_is_block_kind(k) || nt_is_scope_owner_kind(k)) return NULL;
  }
  int dr = a >= 0 ? nt_ref(nt, a, "receiver") : -1;
  int body = dr >= 0 ? par[a] : -1;
  int cls = body >= 0 && nt_kind(nt, body) == NK_StatementsNode
            ? par[body] : -1;
  if (cls < 0 || nt_kind(nt, cls) != NK_ClassNode ||
      nt_ref(nt, cls, "body") != body)
    return NULL;
  int cp = class_def_path(nt, cls);
  const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  if (!cn || md_const_rebound_for(nt, cn, core)) return NULL;
  NodeKind drk = nt_kind(nt, dr);
  if (drk == NK_SelfNode) return cn;
  if (drk == NK_ConstantReadNode && sp_streq(nt_str(nt, dr, "name"), cn))
    return cn;
  return NULL;
}

/* Is `rd` a read of the one parameter, never written, of a mixin hook: a
   module's `def self.included(base)` or `def self.prepended(base)` (or the
   same def in its `class << self`), or a class's `def self.inherited(base)`?
   Ruby passes these the class or module that mixes the module in or
   subclasses the class, never an object (an extended hook's is the object
   extended, which may be nil, whose extend mixes into NilClass). The read
   is at the depth of the hook's scope: a block between that declares the
   name holds its own. The hook's module or class node (ModuleNode for an
   included or prepended hook, ClassNode for an inherited one), or -1. */
static int md_hook_param_owner(const NodeTable *nt, const int *par, int rd) {
  if (rd < 0 || nt_kind(nt, rd) != NK_LocalVariableReadNode) return -1;
  const char *vn = nt_str(nt, rd, "name");
  int d = par[rd], blocks = 0;
  for (; d >= 0 && nt_kind(nt, d) != NK_DefNode; d = par[d]) {
    NodeKind k = nt_kind(nt, d);
    if (nt_is_scope_owner_kind(k) || k == NK_LambdaNode) return -1;
    blocks += k == NK_BlockNode;
  }
  if (d < 0 || !vn || nt_int(nt, rd, "depth", 0) != blocks) return -1;
  const char *dn = nt_str(nt, d, "name");
  int hook_of_module = dn && (sp_streq(dn, "included") || sp_streq(dn, "prepended"));
  if (!hook_of_module && !(dn && sp_streq(dn, "inherited"))) return -1;
  int dr = nt_ref(nt, d, "receiver"), body = par[d], owner = body >= 0 ? par[body] : -1;
  if (owner < 0 || nt_kind(nt, body) != NK_StatementsNode) return -1;
  if (dr >= 0) {
    if (nt_kind(nt, dr) != NK_SelfNode) return -1;
  } else {
    /* `def included(base)` in the module's `class << self` */
    int e = nt_kind(nt, owner) == NK_SingletonClassNode ? nt_ref(nt, owner, "expression") : -1;
    if (e < 0 || nt_kind(nt, e) != NK_SelfNode) return -1;
    owner = par[owner] >= 0 ? par[par[owner]] : -1;
    if (owner < 0) return -1;
  }
  if (nt_kind(nt, owner) != (hook_of_module ? NK_ModuleNode : NK_ClassNode)) return -1;
  int ps = nt_ref(nt, d, "parameters"), rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  if (rn != 1 || nt_kind(nt, rq[0]) != NK_RequiredParameterNode || !sp_streq(nt_str(nt, rq[0], "name"), vn)) return -1;
  /* (nor in another parameter's default, `def self.included(base, o = (base = nil))`) */
  if (lr_local_written(nt, ps, vn) || lr_local_written(nt, nt_ref(nt, d, "body"), vn)) return -1;
  return owner;
}

/* Is `call` an extend of the class a mixin hook fires on, `base.extend M`
   (md_hook_param_owner)? An extend of a class gives it singleton methods
   only: it changes no answer of method_defined? on any class (a guard in a
   `class << self` body is not folded); what it may run besides, an
   extended hook or an extend_object, is a method body this scan reads too. */
static int md_extend_of_hook_param(const NodeTable *nt, const int *par, int call) {
  return nt_name_is(nt, call, SYM_EXTEND) &&
         md_hook_param_owner(nt, par, nt_ref(nt, call, "receiver")) >= 0;
}

/* The module or class of the mixin hook whose class `call` acts on
   (md_hook_param_owner): `base.include M`, or a receiverless or self call
   straight in the block of `base.class_eval do ... end` (module_eval,
   class_exec, module_exec), whose self is base. -1 where it is not so. */
static int md_hook_self_owner(const NodeTable *nt, const int *par, int call) {
  int r = nt_ref(nt, call, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return md_hook_param_owner(nt, par, r);
  int a = par[call];
  for (; a >= 0 && nt_kind(nt, a) != NK_BlockNode; a = par[a])
    if (nt_is_scope_owner_kind(nt_kind(nt, a)) || nt_kind(nt, a) == NK_LambdaNode) return -1;
  int holder = a >= 0 ? par[a] : -1;
  if (holder < 0 || nt_kind(nt, holder) != NK_CallNode || nt_ref(nt, holder, "block") != a) return -1;
  const char *hn = nt_str(nt, holder, "name");
  if (!hn || !(sp_streq(hn, "class_eval") || sp_streq(hn, "module_eval") ||
               sp_streq(hn, "class_exec") || sp_streq(hn, "module_exec"))) return -1;
  return md_hook_param_owner(nt, par, nt_ref(nt, holder, "receiver"));
}

/* The class or module whose own body holds `call` straight (a modifier
   `if` or `unless` between, no def, block or other scope), or -1. */
static int md_body_owner(const NodeTable *nt, const int *par, int call) {
  int a = par[call];
  while (a >= 0 && (nt_kind(nt, a) == NK_StatementsNode || nt_kind(nt, a) == NK_IfNode ||
                    nt_kind(nt, a) == NK_UnlessNode)) {
    int up = par[a];
    if (up >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, up)) && nt_ref(nt, up, "body") == a) return up;
    a = up;
  }
  return -1;
}

static const char *md_def_leaf(const NodeTable *nt, int def) {
  int cp = class_def_path(nt, def);
  return cp >= 0 ? nt_str(nt, cp, "name") : NULL;
}

/* Is node n in a method body (or a block or lambda body) that cannot have
   run before the guard at before_p? What it does then cannot change the
   guard's answer: an include there, a send that may be one, a call of a
   hook. Code a class body or the top level of the program's tree runs is
   not taken for late; a node of a tree not under the program (the body a
   splice was cloned from) is asked as md_has_pending_body_mutator asks it. */
static int md_late(Compiler *c, const int *par, int n, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  if (md_deferred_owner(nt, par, n) >= 0) return !md_in_deferred_body_before(c, nt, par, n, before_p);
  int root = n;
  while (par[root] >= 0) root = par[root];
  return nt_kind(nt, root) != NK_ProgramNode && !elab_node_in_unentered_deferred_file(c, n);
}

/* Is `call` a send (send, __send__, public_send) on self, or with no
   receiver, written straight in an instance method of a class of the
   program (no block between, which may rebind self), a class that is not
   Object, BasicObject, Kernel, Module or Class, and whose headers put
   neither Module nor Class above it? Its self is then an instance of a
   plain class, which answers none of Module's methods that change a
   class's methods (include, define_method, alias_method, attr_*, the
   visibility calls...): what such a send reaches is an instance method of
   the program, whose body this scan reads in its own right, or Object's
   own (extend, define_singleton_method, instance_eval), which reach the
   object's singleton class alone. actionpack's Journey::Visitors dispatch
   `send(name, node)` so. */
static int md_send_on_plain_instance(const NodeTable *nt, const int *par, int call) {
  int r = nt_ref(nt, call, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return 0;
  int d = par[call];
  for (; d >= 0 && nt_kind(nt, d) != NK_DefNode; d = par[d]) {
    NodeKind k = nt_kind(nt, d);
    if (nt_is_block_kind(k) || nt_is_scope_owner_kind(k)) return 0;
  }
  if (d < 0 || nt_ref(nt, d, "receiver") >= 0) return 0;
  int up = par[d];
  /* (`private def m ...`: the def is the visibility call's argument) */
  if (up >= 0 && nt_kind(nt, up) == NK_ArgumentsNode && par[up] >= 0 && nt_kind(nt, par[up]) == NK_CallNode &&
      nt_ref(nt, par[up], "receiver") < 0 && visibility_of_name(nt_str(nt, par[up], "name")) > 0)
    up = par[par[up]];
  int cls = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? par[up] : -1;
  if (cls < 0 || nt_kind(nt, cls) != NK_ClassNode || nt_ref(nt, cls, "body") != up) return 0;
  int cp = class_def_path(nt, cls);
  const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  if (!cn || sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || sp_streq(cn, "Kernel") ||
      sp_streq(cn, "Module") || sp_streq(cn, "Class"))
    return 0;
  return !md_class_may_be_super(nt, cn, "Module", 0) && !md_class_may_be_super(nt, cn, "Class", 0);
}

/* May module `mod` (leaf name) reach class `target`'s ancestors, so that
   its included or prepended hook fires on target or a superclass of it?
   Its includers are the classes and modules whose own bodies include or
   prepend it, and, through a module, that module's includers in turn. 1
   where that cannot be told: an include given what may be a module no
   constant names, one outside a class or module body (in a method, a
   block, a `class << self`), a send of include, or too many modules to
   follow. A call that cannot have run before the guard (md_late) is passed
   over. */
static int md_includers_may_reach(Compiler *c, const int *par, const char *mod, const char *target,
                                  LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  const char *set[64];
  int ns = 0, done = 0;
  set[ns++] = mod;
  while (!done) {
    done = 1;
    NT_FOREACH_KIND(nt, NK_CallNode, k) {
      const char *kn = nt_str(nt, k, "name");
      if (!kn || (!is_send_family(kn) && !sp_streq(kn, "include") && !sp_streq(kn, "prepend")) ||
          md_late(c, par, k, before_p))
        continue;
      if (is_send_family(kn)) {
        if (md_send_on_plain_instance(nt, par, k)) continue;
        int ac = 0;
        const int *av = nt_call_args(nt, k, &ac);
        /* (a name alone, `request.send(m)`: nothing handed to it is a module to mix in, as
           md_has_pending_body_mutator has it for a mutator) */
        if (ac == 1 && nt_ref(nt, k, "block") < 0) continue;
        const char *sn = ac >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
        /* (a mixin sent so to a builtin class or a module it holds raises at the send) */
        if (ac >= 1 && !sn && nt_kind(nt, av[0]) != NK_StringNode && target && is_builtin_class_name(target)) continue;
        if (ac < 1 || !sn || sp_streq(sn, "include") || sp_streq(sn, "prepend")) return 1;
        continue;
      }
      int ac = 0, hit = 0;
      const int *av = nt_call_args(nt, k, &ac);
      for (int i = 0; i < ac && !hit; i++) {
        if (!nt_is_const_ref_kind(nt_kind(nt, av[i]))) {
          if (!md_arg_no_module(nt, av[i]) && nt_kind(nt, av[i]) != NK_KeywordHashNode) return 1;
          continue;
        }
        const char *an = nt_str(nt, av[i], "name");
        if (!an) return 1;
        for (int j = 0; j < ns && !hit; j++) hit = sp_streq(set[j], an);
      }
      if (!hit) continue;
      int r = nt_ref(nt, k, "receiver"), own = -1;
      const char *on = NULL;
      if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
        own = md_body_owner(nt, par, k);
        if (own < 0 || !(on = md_def_leaf(nt, own))) return 1;
      } else if (nt_is_const_ref_kind(nt_kind(nt, r))) {
        on = nt_str(nt, r, "name");
        if (!on) return 1;
        NT_FOREACH_KIND(nt, NK_ModuleNode, mn) {
          const char *ml = md_def_leaf(nt, mn);
          if (ml && sp_streq(ml, on)) { own = mn; break; }
        }
      } else {
        return 1;
      }
      if (own >= 0 && nt_kind(nt, own) == NK_ModuleNode) {
        int seen = 0;
        for (int j = 0; j < ns && !seen; j++) seen = sp_streq(set[j], on);
        if (seen) continue;
        if (ns == (int)(sizeof set / sizeof set[0])) return 1;
        set[ns++] = on;
        done = 0;
      } else if (md_class_may_be_super(nt, target, on, target && is_builtin_class_name(target))) {
        return 1;
      }
    }
  }
  return 0;
}

/* A receiverless (or self) call in the body of class C itself, outside any
   def, or in the block of a literal Array's iterator there
   (`%w[id name].each { |c| define_method(c) { ... } }`, whose block keeps
   the body's self), maybe the value of an assignment: self is C, and what
   it defines lands there. C's leaf name; NULL where that is not so, or
   where the name may stand for another class (md_const_rebound). */
static const char *md_class_body_self(const NodeTable *nt, const int *par, int call, int core) {
  static const char *const iters[] = { "each", "each_with_index", "each_with_object", "map", "each_slice", NULL };
  int r = nt_ref(nt, call, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return NULL;
  for (int a = par[call]; a >= 0; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_StatementsNode) {
      int cls = par[a];
      if (cls < 0 || nt_kind(nt, cls) != NK_ClassNode) continue;
      if (nt_ref(nt, cls, "body") != a) return NULL;
      int cp = class_def_path(nt, cls);
      const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
      return cn && !md_const_rebound_for(nt, cn, core) ? cn : NULL;
    }
    if (k == NK_BlockNode) {
      int owner = par[a], ok = 0;
      const char *on = owner >= 0 && nt_kind(nt, owner) == NK_CallNode && nt_ref(nt, owner, "block") == a
                       ? nt_str(nt, owner, "name") : NULL;
      int orv = on ? nt_ref(nt, owner, "receiver") : -1;
      for (int i = 0; on && iters[i]; i++) ok |= sp_streq(on, iters[i]);
      if (!ok || orv < 0 || nt_kind(nt, orv) != NK_ArrayNode) return NULL;
      a = owner;
      continue;
    }
    if (k == NK_ConstantWriteNode || k == NK_LocalVariableWriteNode) continue;
    return NULL;
  }
  return NULL;
}

static int md_hook_name(const char *n) {
  return n && (sp_streq(n, "included") || sp_streq(n, "prepended") || sp_streq(n, "inherited") ||
               sp_streq(n, "append_features") || sp_streq(n, "prepend_features"));
}

/* May a mixin hook be called other than by Ruby at a mixin or a subclass,
   with a class that does not mix the module in or subclass the class
   (`Hook.included(String)`, `included(base)` in the module's own method,
   `Other.inherited(String)`)? A call of a hook's name given arguments, or
   the name as a Symbol or String, which a send, a method or an alias may
   take, says so. A hook's own `super`, Concern's `included do ... end`
   and the calls the load walk makes as Ruby fires a hook
   (`Super.__send__(:inherited, self)` first in a class's body,
   NT_PF_EVENT_HOOK) do not, nor one that cannot have run before the guard
   (md_late). */
static int md_event_hook_arg(const NodeTable *nt, const int *par, int y) {
  int a = par[y], k = a >= 0 ? par[a] : -1;
  return k >= 0 && nt_kind(nt, a) == NK_ArgumentsNode && nt_pass_flag(nt, k, NT_PF_EVENT_HOOK);
}
static int md_hook_called_explicitly(Compiler *c, const int *par, const char *target, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  /* (a hook's name in a table reaches a call only through a send of a name the run gives, and a hook called so raises
     where it changes a builtin class it is given) */
  const int builtin = target && is_builtin_class_name(target);
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    if (!md_hook_name(nt_str(nt, k, "name")) || nt_pass_flag(nt, k, NT_PF_EVENT_HOOK) || md_late(c, par, k, before_p))
      continue;
    int ac = 0, b = nt_ref(nt, k, "block");
    nt_call_args(nt, k, &ac);
    if (ac > 0 || (b >= 0 && nt_kind(nt, b) == NK_BlockArgumentNode)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_SymbolNode, y)
    if (md_hook_name(nt_str(nt, y, "value")) && !md_event_hook_arg(nt, par, y) &&
        !(builtin && par[y] >= 0 && nt_kind(nt, par[y]) == NK_ArrayNode) && !md_late(c, par, y, before_p)) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, y)
    if (md_hook_name(nt_str(nt, y, "content")) && !md_event_hook_arg(nt, par, y) && !md_late(c, par, y, before_p)) return 1;
  return 0;
}

/* Can the mutator `call` change what class `target` (NULL: not known)
   answers?  Not where its self is a class of the program's own that is
   neither target nor a superclass of it (net/protocol's protocol_param,
   whose module_eval cannot reach Time's `method_defined?(:xmlschema)`;
   a model's reader loop in its class body, which cannot reach Time's
   `method_defined?(:to_date)`), nor where its self is the class a mixin
   hook fires on (md_hook_self_owner) and the hook's module cannot reach
   target's ancestors (md_includers_may_reach: ActiveSupport::LoggerSilence's
   included hook includes LoggerThreadSafeLevel in a logger, never a
   Hash), or the inherited hook's class is not target or a superclass of
   it, unless a hook may be called explicitly (md_hook_called_explicitly). */
static int md_call_may_reach(Compiler *c, const int *par, int call,
                             const char *target, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  if (!target) return 1;
  const int core = is_builtin_class_name(target);
  const char *cn = md_singleton_def_class(nt, par, call, core);
  if (!cn) cn = md_class_body_self(nt, par, call, core);
  if (!cn) {
    int own = md_hook_self_owner(nt, par, call);
    const char *on = own >= 0 ? md_def_leaf(nt, own) : NULL;
    if (!on || md_hook_called_explicitly(c, par, target, before_p)) return 1;
    if (nt_kind(nt, own) == NK_ModuleNode) return md_includers_may_reach(c, par, on, target, before_p);
    return md_core_name(on) || md_class_may_be_super(nt, target, on, core);
  }
  if (md_core_name(cn)) return 1;
  return md_class_may_be_super(nt, target, cn, core);
}

/* May Ruby itself call a method named n, with no call in the program
   spelling it: a method a core class has (a conversion, an operator, each,
   hash, write), a hook, a setter's or a predicate's protocol name? */
static int md_name_ruby_calls(const char *n) {
  if (!n || !*n) return 1;
  if (is_hook_protocol_name(n) || is_definition_hook_name(n) || is_initialize_hook_name(n) || is_implicitly_private_name(n))
    return 1;
  if (!((n[0] >= 'a' && n[0] <= 'z') || n[0] == '_')) return 1;   /* (an operator) */
  static const char *const pre[] = { "to_", "marshal_", "encode_", "init", "respond_to", "method_", "const_", "deconstruct", "_", NULL };
  for (int i = 0; pre[i]; i++) if (strncmp(n, pre[i], strlen(pre[i])) == 0) return 1;
  return builtin_method_known_any(n) || core_method_name_any(n) ? 2 : 0;
}
/* ...def d: as its name says, but where the name is only some core class's method (2 above), not when d is a
   plain method or a `def self.` of a class of the program whose superclasses are the program's, or a `def self.`
   of a module of the program, and the name is none Ruby calls on an object of any class: a method of Object,
   Kernel, Module, Class, Comparable or Enumerable, or one of the duck-typed protocols (each, call, write, ...).
   Minitest's `run` shares Thread#run's name and no Thread is a Minitest::Test. */
static int md_def_ruby_calls(const NodeTable *nt, const int *par, int d) {
  const char *n = nt_str(nt, d, "name");
  int r = md_name_ruby_calls(n);
  if (r != 2) return r;
  if (!core_method_name_any(n)) return 1;
  if (core_method_vis("Class", n, 1, NULL) > 0 || core_method_vis("Comparable", n, 1, NULL) > 0 ||
      core_method_vis("Enumerable", n, 1, NULL) > 0)
    return 1;
  static const char *const duck[] = {
    "each", "call", "succ", "pred", "size", "length", "coerce", "write", "read", "readpartial", "read_nonblock",
    "write_nonblock", "close", "closed?", "flush", "sync", "fileno", "getbyte", "getc", "eof?", "eof", "begin", "end",
    "exclude_end?", "first", "last", "min", "max", "step", "exception", "message", "detailed_message", "full_message",
    "backtrace", "set_backtrace", "backtrace_locations", "cause", "rand", "bytes", "next", "peek", "rewind", "resume",
    "dig", "fetch", "key?", "default", "each_pair", "each_entry", "each_with_index", "lazy", "force", "divmod", "zero?",
    "negative?", "positive?", "nonzero?", "abs", "floor", "ceil", "round", "truncate", "div", "quo", "fdiv", "modulo",
    "remainder", "integer?", "real?", "finite?", "infinite?", "numerator", "denominator", "path", "encoding", "arity",
    "lambda?", "parameters", "join", "name", "yield", "value", "wait", "signal", "lock", "unlock", "locked?", "sleep",
    "pretty_print", "pretty_print_cycle", NULL,
  };
  for (int i = 0; duck[i]; i++) if (sp_streq(n, duck[i])) return 1;
  int dr = nt_ref(nt, d, "receiver");
  if (dr >= 0 && nt_kind(nt, dr) != NK_SelfNode) return 1;
  int up = par[d];
  /* (`private def m ...`: the def is the visibility call's argument) */
  if (up >= 0 && nt_kind(nt, up) == NK_ArgumentsNode && par[up] >= 0 && nt_kind(nt, par[up]) == NK_CallNode &&
      nt_ref(nt, par[up], "receiver") < 0 && visibility_of_name(nt_str(nt, par[up], "name")) > 0)
    up = par[par[up]];
  int cls = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? par[up] : -1;
  if (cls < 0 || nt_ref(nt, cls, "body") != up) return 1;
  NodeKind ck = nt_kind(nt, cls);
  if (ck != NK_ClassNode && !(ck == NK_ModuleNode && dr >= 0)) return 1;
  int cp = ck == NK_ClassNode ? class_def_path(nt, cls) : nt_ref(nt, cls, "constant_path");
  const char *cur = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  if (!cur) return 1;
  if (ck == NK_ModuleNode) return md_core_name(cur) || md_const_rebound(nt, cur);
  for (int depth = 0; depth < 64; depth++) {
    const char *next;
    if (md_core_name(cur) || md_header_super(nt, cur, &next) <= 0) return 1;
    if (!next) return 0;
    cur = next;
  }
  return 1;
}
/* Is node n in the block of a receiverless at_exit, which runs after the
   whole load? (Not where the program defines at_exit itself.) */
static int md_in_at_exit_block(const NodeTable *nt, const int *par, int n) {
  for (int a = par[n]; a >= 0; a = par[a]) {
    if (nt_kind(nt, a) != NK_BlockNode || par[a] < 0 || nt_kind(nt, par[a]) != NK_CallNode) continue;
    int call = par[a];
    const char *cn = nt_str(nt, call, "name");
    if (cn && sp_streq(cn, "at_exit") && nt_ref(nt, call, "block") == a && nt_ref(nt, call, "receiver") < 0) return 1;
  }
  return 0;
}
/* When node n runs against the guard at before_p: 0 never before it (a
   statement after it, a body made after it, an at_exit block), 1 it may
   (a load-time statement, a block's or a lambda's body), 2 only if its
   def is called before it (*def the def) */
static int md_site_runs(Compiler *c, const int *par, int n, LoadPoint before_p, int *def) {
  const NodeTable *nt = c->nt;
  if (md_in_at_exit_block(nt, par, n)) return 0;
  int owner = md_deferred_owner(nt, par, n);
  if (owner < 0) {
    int root = n;
    while (par[root] >= 0) root = par[root];
    if (nt_kind(nt, root) != NK_ProgramNode) return 1;
    if (before_p.region < 0) return 1;
    for (int a = n, d = 0; a >= 0 && d < 64; a = par[a], d++) {
      LoadPoint ap = elab_point_of(c, a);
      if (ap.region >= 0) return elab_cmp(ap, before_p) == PROG_AFTER ? 0 : 1;
      /* (a statement the walk has not come to yet) */
      if (par[a] >= 0 && nt_kind(nt, par[a]) == NK_StatementsNode) return elab_walk_strictly_after(c, a, before_p) ? 0 : 1;
    }
    return 1;
  }
  if (!md_in_deferred_body_before(c, nt, par, n, before_p)) return 0;
  if (nt_kind(nt, owner) != NK_DefNode) return 1;
  *def = owner;
  return 2;
}
static int md_expr_is_proc_or_nil(Compiler *c, const int *par, int expr, int depth);

/* Is `expr` the `&blk` parameter of its enclosing `DefNode` (and never
   reassigned inside that def)? */
static int md_local_is_def_block_param(const NodeTable *nt, const int *par, int expr) {
  if (expr < 0 || nt_kind(nt, expr) != NK_LocalVariableReadNode) return 0;
  const char *en = nt_str(nt, expr, "name");
  if (!en) return 0;
  for (int a = par[expr]; a >= 0; a = par[a]) {
    if (nt_kind(nt, a) != NK_DefNode) continue;
    int ps = nt_ref(nt, a, "parameters"), bp = ps >= 0 ? nt_ref(nt, ps, "block") : -1;
    const char *bn = bp >= 0 ? nt_str(nt, bp, "name") : NULL;
    return bn && sp_streq(bn, en) && !lr_local_written(nt, nt_ref(nt, a, "body"), bn);
  }
  return 0;
}

/* Is `val` an empty Hash initializer (`{}` or `Hash.new { |h, k| h[k] = [] }`)? */
static int md_is_empty_hash_of_arrays_init(Compiler *c, int val) {
  const NodeTable *nt = c->nt;
  if (val < 0) return 0;
  NodeKind k = nt_kind(nt, val);
  if (k == NK_HashNode) {
    int en = 0;
    nt_arr(nt, val, "elements", &en);
    return en == 0;
  }
  if (k != NK_CallNode || !nt_name_is(nt, val, SYM_NEW)) return 0;
  int r = nt_ref(nt, val, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !sp_streq(nt_str(nt, r, "name") ? nt_str(nt, r, "name") : "", "Hash"))
    return 0;
  int ac = 0;
  nt_call_args(nt, val, &ac);
  if (ac != 0) return 0;
  int blk = nt_ref(nt, val, "block");
  if (blk < 0) return 1;
  if (nt_kind(nt, blk) != NK_BlockNode) return 0;
  int body = nt_ref(nt, blk, "body"), bn = 0;
  const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1 || nt_kind(nt, bs[0]) != NK_CallNode || !sp_streq(nt_str(nt, bs[0], "name") ? nt_str(nt, bs[0], "name") : "", "[]="))
    return 0;
  int sac = 0;
  const int *sav = nt_call_args(nt, bs[0], &sac);
  if (sac != 2 || nt_kind(nt, sav[1]) != NK_ArrayNode) return 0;
  int aen = 0;
  nt_arr(nt, sav[1], "elements", &aen);
  return aen == 0;
}

/* Can `arg` (the 1st argument of `instance_variable_set`) evaluate to `iv`
   (e.g. `"@load_hooks"`) or `bare` (`"load_hooks"`) at runtime? Handles
   literal Symbols/Strings, interpolated strings/symbols with anchored parts
   (md_interp_can_be), `"@#{var}"` where `var` is a literal-Array `.each`
   block parameter, and `"@#{var}"` inside a `case var; when :a, :b; ...`. */
static int md_ivs_arg_may_match(Compiler *c, const int *par, int call, int arg,
                                const char *iv, const char *bare) {
  const NodeTable *nt = c->nt;
  const char *an = vis_arg_name(nt, arg);
  if (an) return sp_streq(an, iv) || sp_streq(an, bare);
  NodeKind ak = nt_kind(nt, arg);
  if (ak != NK_InterpolatedStringNode && ak != NK_InterpolatedSymbolNode) return 1;
  if (!md_interp_can_be(nt, arg, iv)) return 0;
  int pn = 0;
  const int *parts = nt_arr(nt, arg, "parts", &pn);
  if (pn != 2 || nt_kind(nt, parts[0]) != NK_StringNode || nt_kind(nt, parts[1]) != NK_EmbeddedStatementsNode)
    return 1;
  const char *pfx = nt_str(nt, parts[0], "content");
  if (!pfx || !sp_streq(pfx, "@")) return 1;
  int es = nt_ref(nt, parts[1], "statements"), bn = 0;
  const int *bs = es >= 0 && nt_kind(nt, es) == NK_StatementsNode ? nt_arr(nt, es, "body", &bn) : NULL;
  if (bn != 1 || nt_kind(nt, bs[0]) != NK_LocalVariableReadNode) return 1;
  const char *vn = nt_str(nt, bs[0], "name");
  if (!vn) return 1;
  /* Case 1: `var` is a block parameter of a literal Array's `.each`. */
  if (nt_int(nt, bs[0], "depth", 0) == 0) {
    int blk = par[call];
    while (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode && nt_kind(nt, blk) != NK_DefNode && nt_kind(nt, blk) != NK_LambdaNode)
      blk = par[blk];
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && !lr_local_written(nt, nt_ref(nt, blk, "body"), vn)) {
      int ec = par[blk];
      const char *bp = block_param_name(c, blk, 0);
      if (bp && !block_param_name(c, blk, 1) && sp_streq(bp, vn) && ec >= 0 &&
          nt_kind(nt, ec) == NK_CallNode && nt_ref(nt, ec, "block") == blk && nt_name_is(nt, ec, SYM_EACH)) {
        int rcv = nt_ref(nt, ec, "receiver");
        if (rcv >= 0 && nt_kind(nt, rcv) == NK_ArrayNode) {
          int en = 0;
          const int *el = nt_arr(nt, rcv, "elements", &en);
          int all_lit = 1;
          for (int i = 0; i < en; i++) {
            const char *ev = vis_arg_name(nt, el[i]);
            if (!ev) { all_lit = 0; break; }
            if (sp_streq(ev, bare)) return 1;
          }
          if (all_lit) return 0;
        }
      }
    }
  }
  /* Case 2: `call` is inside `case var; when :a, :b; ...` with literal conditions. */
  for (int a = par[call]; a >= 0; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode || nt_is_class_or_mod_kind(k)) break;
    if (k != NK_WhenNode) continue;
    int cs = par[a];
    if (cs < 0 || nt_kind(nt, cs) != NK_CaseNode) continue;
    int pred = nt_ref(nt, cs, "predicate");
    if (pred < 0 || nt_kind(nt, pred) != NK_LocalVariableReadNode) continue;
    const char *pn_str = nt_str(nt, pred, "name");
    if (!pn_str || !sp_streq(pn_str, vn) || lr_local_written(nt, nt_ref(nt, a, "statements"), vn)) continue;
    int cn = 0;
    const int *conds = nt_arr(nt, a, "conditions", &cn);
    int all_lit = cn > 0;
    for (int i = 0; i < cn; i++) {
      const char *cv = vis_arg_name(nt, conds[i]);
      if (!cv) { all_lit = 0; break; }
      if (sp_streq(cv, bare)) return 1;
    }
    if (all_lit) return 0;
  }
  return 1;
}

/* Does every write/mutation of ivar `iv` in the program leave it as a
   Hash-of-Arrays (when `indexed`) or Array (when `!indexed`) whose pushed
   elements (at `slot` of a pushed ArrayNode when `slot >= 0`, or the pushed
   element itself when `slot < 0`) are provably Proc or nil? When `slot == -2`,
   checks that `iv` itself is only ever written with Proc or nil directly. */
static int md_ivar_holds_proc_or_nil(Compiler *c, const int *par, const char *iv,
                                     int indexed, int slot, int depth) {
  const NodeTable *nt = c->nt;
  if (!iv || iv[0] != '@' || depth > 4) return 0;
  const char *bare = iv + 1;
  /* Check no dynamic or matching instance_variable_set / attr_writer / attr_accessor. */
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn) continue;
    int ac = 0;
    const int *av = nt_call_args(nt, call, &ac);
    if (sp_streq(cn, "instance_variable_set")) {
      if (ac < 1 || md_ivs_arg_may_match(c, par, call, av[0], iv, bare)) return 0;
    } else if (sp_streq(cn, "attr_writer") || sp_streq(cn, "attr_accessor")) {
      for (int i = 0; i < ac; i++) {
        const char *an = vis_arg_name(nt, av[i]);
        if (!an || sp_streq(an, bare)) return 0;
      }
    }
  }
  /* Check every write to `iv`. */
  const NodeKind bad_wk[] = { NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableAndWriteNode,
                              NK_InstanceVariableTargetNode };
  for (int wi = 0; wi < 3; wi++)
    NT_FOREACH_KIND(nt, bad_wk[wi], w) {
      const char *wn = nt_str(nt, w, "name");
      if (wn && sp_streq(wn, iv)) return 0;
    }
  const NodeKind wr_wk[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode };
  for (int wi = 0; wi < 2; wi++)
    NT_FOREACH_KIND(nt, wr_wk[wi], w) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, iv)) continue;
      int val = nt_ref(nt, w, "value");
      if (slot == -2) {
        if (!md_expr_is_proc_or_nil(c, par, val, depth + 1)) return 0;
      } else if (indexed) {
        if (!md_is_empty_hash_of_arrays_init(c, val)) return 0;
      } else {
        int aen = 0;
        if (val < 0 || nt_kind(nt, val) != NK_ArrayNode) return 0;
        nt_arr(nt, val, "elements", &aen);
        if (aen != 0) return 0;
      }
    }
  if (slot == -2) return 1;
  /* For container ivars, check every read of `iv` is a known safe operation. */
  NT_FOREACH_KIND(nt, NK_InstanceVariableReadNode, r) {
    const char *rn = nt_str(nt, r, "name");
    if (!rn || !sp_streq(rn, iv)) continue;
    int p = par[r];
    if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != r) return 0;
    const char *pn = nt_str(nt, p, "name");
    if (!pn) return 0;
    if (indexed) {
      if (sp_streq(pn, "clear") || sp_streq(pn, "empty?") || sp_streq(pn, "delete") || sp_streq(pn, "key?"))
        continue;
      if (!sp_streq(pn, "[]")) return 0;
      int idx_call = p;
      p = par[p];
      if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != idx_call) return 0;
      pn = nt_str(nt, p, "name");
      if (!pn) return 0;
    }
    if (sp_streq(pn, "each") || sp_streq(pn, "empty?") || sp_streq(pn, "clear") || sp_streq(pn, "include?"))
      continue;
    if (sp_streq(pn, "<<") || sp_streq(pn, "push") || sp_streq(pn, "append")) {
      int ac = 0;
      const int *av = nt_call_args(nt, p, &ac);
      if (ac < 1) return 0;
      for (int i = 0; i < ac; i++) {
        if (slot >= 0) {
          if (nt_kind(nt, av[i]) != NK_ArrayNode) return 0;
          int en = 0;
          const int *el = nt_arr(nt, av[i], "elements", &en);
          if (slot >= en || !md_expr_is_proc_or_nil(c, par, el[slot], depth + 1)) return 0;
        } else {
          if (!md_expr_is_proc_or_nil(c, par, av[i], depth + 1)) return 0;
        }
      }
      continue;
    }
    return 0;
  }
  return 1;
}

/* Is expression `expr` provably a Proc (or nil) at runtime, never a Symbol
   (so `&expr` cannot invoke `Symbol#to_proc` on an unspelled method name)? */
static int md_expr_is_proc_or_nil(Compiler *c, const int *par, int expr, int depth) {
  const NodeTable *nt = c->nt;
  if (expr < 0 || depth > 4) return 0;
  NodeKind ek = nt_kind(nt, expr);
  if (ek == NK_NilNode || ek == NK_LambdaNode) return 1;
  if (ek == NK_InstanceVariableReadNode) {
    return md_ivar_holds_proc_or_nil(c, par, nt_str(nt, expr, "name"), 0, -2, depth + 1);
  }
  if (ek != NK_LocalVariableReadNode) return 0;
  if (md_local_is_def_block_param(nt, par, expr)) return 1;
  const char *vn = nt_str(nt, expr, "name");
  if (!vn) return 0;
  /* Check if `expr` is a block parameter of `@iv[k].each { |p0, p1| ... }` or `@iv.each { |p0| ... }`. */
  int scope = par[expr];
  while (scope >= 0 && nt_kind(nt, scope) != NK_BlockNode && nt_kind(nt, scope) != NK_DefNode && nt_kind(nt, scope) != NK_LambdaNode)
    scope = par[scope];
  if (scope >= 0 && nt_kind(nt, scope) == NK_BlockNode && nt_int(nt, expr, "depth", 0) == 0 &&
      !lr_local_written(nt, nt_ref(nt, scope, "body"), vn)) {
    int p0 = -1, nbp = 0;
    for (int i = 0; i < 8; i++) {
      const char *bpn = block_param_name(c, scope, i);
      if (!bpn) break;
      if (sp_streq(bpn, vn)) p0 = i;
      nbp++;
    }
    int ec = par[scope];
    if (p0 >= 0 && ec >= 0 && nt_kind(nt, ec) == NK_CallNode && nt_ref(nt, ec, "block") == scope &&
        nt_name_is(nt, ec, SYM_EACH)) {
      int rcv = nt_ref(nt, ec, "receiver");
      int slot = nbp > 1 ? p0 : -1;
      if (rcv >= 0 && nt_kind(nt, rcv) == NK_InstanceVariableReadNode)
        return md_ivar_holds_proc_or_nil(c, par, nt_str(nt, rcv, "name"), 0, slot, depth + 1);
      if (rcv >= 0 && nt_kind(nt, rcv) == NK_CallNode && sp_streq(nt_str(nt, rcv, "name") ? nt_str(nt, rcv, "name") : "", "[]")) {
        int ir = nt_ref(nt, rcv, "receiver");
        if (ir >= 0 && nt_kind(nt, ir) == NK_InstanceVariableReadNode)
          return md_ivar_holds_proc_or_nil(c, par, nt_str(nt, ir, "name"), 1, slot, depth + 1);
      }
    }
  }
  /* Check if `expr` is a required positional parameter `#k` of its enclosing def,
     never reassigned, and every call site of that def name passes a Proc or nil. */
  int d = par[expr];
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode) {
    if (nt_kind(nt, d) == NK_LambdaNode || nt_is_class_or_mod_kind(nt_kind(nt, d))) return 0;
    d = par[d];
  }
  if (d < 0 || lr_local_written(nt, nt_ref(nt, d, "body"), vn)) return 0;
  const char *dn = nt_str(nt, d, "name");
  if (!dn || md_def_ruby_calls(nt, par, d)) return 0;
  int ps = nt_ref(nt, d, "parameters"), rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  int pidx = -1;
  for (int i = 0; i < rn; i++) {
    if (nt_kind(nt, rq[i]) == NK_RequiredParameterNode && sp_streq(nt_str(nt, rq[i], "name") ? nt_str(nt, rq[i], "name") : "", vn)) {
      pidx = i;
      break;
    }
  }
  if (pidx < 0) return 0;
  /* Ensure `dn` is not reached indirectly via Symbol, String, or alias. */
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) {
    const char *yv = nt_str(nt, y, "value");
    if (yv && sp_streq(yv, dn)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_StringNode, s) {
    const char *sv = nt_str(nt, s, "content");
    if (sv && sp_streq(sv, dn)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, al) {
    int on = nt_ref(nt, al, "old_name");
    const char *ov = on >= 0 ? nt_str(nt, on, "value") : NULL;
    if (!ov || sp_streq(ov, dn)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !sp_streq(cn, dn)) continue;
    int ac = 0;
    const int *av = nt_call_args(nt, call, &ac);
    if (ac <= pidx) return 0;
    for (int i = 0; i <= pidx; i++) {
      NodeKind aik = nt_kind(nt, av[i]);
      if (aik == NK_SplatNode || aik == NK_KeywordHashNode || aik == NK_ForwardingArgumentsNode) return 0;
    }
    if (!md_expr_is_proc_or_nil(c, par, av[pidx], depth + 1)) return 0;
  }
  return 1;
}

/* If `d` is an instance method defined directly in the body of a plain
   program `ClassNode` (not a core class, not rebound), return that class's
   leaf name; otherwise NULL. Such a method can only run once an instance of
   that class (or a subclass) can exist. */
static const char *md_plain_class_inst_def_owner(const NodeTable *nt, const int *par, int d) {
  if (d < 0 || nt_kind(nt, d) != NK_DefNode || nt_ref(nt, d, "receiver") >= 0) return NULL;
  int up = par[d];
  if (up >= 0 && nt_kind(nt, up) == NK_ArgumentsNode && par[up] >= 0 && nt_kind(nt, par[up]) == NK_CallNode &&
      nt_ref(nt, par[up], "receiver") < 0 && visibility_of_name(nt_str(nt, par[up], "name")) > 0)
    up = par[par[up]];
  int cls = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? par[up] : -1;
  if (cls < 0 || nt_kind(nt, cls) != NK_ClassNode || nt_ref(nt, cls, "body") != up) return NULL;
  int cp = class_def_path(nt, cls);
  const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  if (!cn || md_core_name(cn) || md_const_rebound(nt, cn)) return NULL;
  return cn;
}


/* The class a def of a program class's method_missing, respond_to_missing? or respond_to? is written in (its path
   name), NULL for any other def. Ruby calls such a def on an instance of the class or of a subclass, and on no other
   object. */
static const char *md_mm_class(const NodeTable *nt, const int *par, int d) {
  const char *dn = nt_str(nt, d, "name");
  if (!dn || !(sp_streq(dn, "method_missing") || sp_streq(dn, "respond_to_missing?") || sp_streq(dn, "respond_to?"))) return NULL;
  if (nt_ref(nt, d, "receiver") >= 0) return NULL;
  int up = par[d], cls = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? par[up] : -1;
  if (cls < 0 || nt_kind(nt, cls) != NK_ClassNode || nt_ref(nt, cls, "body") != up) return NULL;
  int cp = class_def_path(nt, cls);
  const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  return cn && !md_const_rebound(nt, cn) ? cn : NULL;
}
/* The method_missing, respond_to_missing? and respond_to? defs of the
   program's classes, by class, and the names read other than as a header's
   own path. */
static MdIdx *md_mm_index(const NodeTable *nt, const int *par) {
  static const char *const reflect[] = { "const_get", "constants", "const_missing", "const_source_location", "load", "eval",
                                         "instance_eval", "class_eval", "module_eval", "constantize", "safe_constantize", NULL };
  MdIdx *x = md_idx(nt);
  if (x->mm_made) return x;
  x->mm_made = 1;
  int cap = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *cn = md_mm_class(nt, par, d);
    if (!cn) continue;
    if (x->mm_n == cap) { cap = cap ? 2 * cap : 16; x->mm = sp_xrealloc(x->mm, sizeof *x->mm * (size_t)cap); }
    char key[300];
    snprintf(key, sizeof key, "%s@%s", nt_str(nt, d, "name"), cn);
    x->mm[x->mm_n] = (MdMm){ d, sp_strint_get(&x->mm_head, cn, 0) - 1, sp_xstrdup(key) };
    sp_strint_put_ref(&x->mm_head, cn, ++x->mm_n, 64);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    for (int i = 0; nm && reflect[i]; i++) if (sp_streq(nm, reflect[i])) x->reflect = 1;
  }
  for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, k ? NK_ConstantPathNode : NK_ConstantReadNode, id) {
      const char *nm = nt_str(nt, id, "name");
      int up = par[id];
      if (nm && !(up >= 0 && nt_kind(nt, up) == NK_ClassNode && nt_ref(nt, up, "constant_path") == id))
        sp_strint_put_ref(&x->named, nm, 1, 64);
    }
  return x;
}

/* May the class object cn (a leaf name), or an object of it, be reached by a site that runs before the guard at
   before_p: a reference to cn or to a class below it (`X.new`, `X[...]`, a constant read), a `new`, `allocate` or `[]`
   in cn's own body, self passed as an argument in cn's own body, or a reflective lookup of a constant anywhere
   (const_get, load, Marshal.load)? A class the program names nowhere before the guard has none there, so a send of a
   name the run computes cannot change it. */
static int md_def_not_called_before(Compiler *c, const int *par, int n, LoadPoint before_p);
static int g_md_reach_stack[64], g_md_reach_n;
/* (a def's body that holds a reference: may the def have been called? A def already being asked is taken as called) */
static int md_reach_def_called(Compiler *c, const int *par, int id, LoadPoint before_p) {
  int def = -1;
  md_site_runs(c, par, id, before_p, &def);
  if (def < 0 || g_md_reach_n >= 64) return 1;
  for (int i = 0; i < g_md_reach_n; i++) if (g_md_reach_stack[i] == def) return 1;
  g_md_reach_stack[g_md_reach_n++] = def;
  int called = !md_def_not_called_before(c, par, id, before_p);
  g_md_reach_n--;
  return called;
}
static void md_link(MdIdx *x, SpStrIntMap *m, const char *key, int *head, int node) {
  if (x->link_n == x->link_cap) { x->link_cap = x->link_cap ? 2 * x->link_cap : 64; x->link = sp_xrealloc(x->link, sizeof *x->link * (size_t)x->link_cap); }
  x->link[x->link_n] = (MdLink){ node, m ? sp_strint_get(m, key, 0) : *head };
  x->link_n++;
  if (m) sp_strint_put_ref(m, key, x->link_n, 64); else *head = x->link_n;
}
static MdIdx *md_reach_index(const NodeTable *nt, const int *par) {
  static const char *const reflect[] = { "const_get", "constants", "const_missing",
                                         "const_source_location", "_load", NULL };
  MdIdx *x = md_idx(nt);
  if (x->reach_made) return x;
  x->reach_made = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int refl = 0, ac = 0;
    for (int i = 0; nm && reflect[i]; i++) refl |= sp_streq(nm, reflect[i]);
    int r = nt_ref(nt, id, "receiver");
    const char *rn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    /* (Marshal's `load` makes any class's objects; YAML's and Psych's only `unsafe_load`) */
    if (rn && sp_streq(rn, "Marshal")) refl |= nm && (sp_streq(nm, "load") || sp_streq(nm, "restore"));
    else if (rn && (sp_streq(rn, "YAML") || sp_streq(rn, "Psych")))
      refl |= nm && (sp_streq(nm, "unsafe_load") || sp_streq(nm, "unsafe_load_file"));
    if (refl) md_link(x, NULL, NULL, &x->any_class, id);
    const int *av = nt_call_args(nt, id, &ac);
    if (nm && (sp_streq(nm, "include") || sp_streq(nm, "prepend") || sp_streq(nm, "extend") ||
               sp_streq(nm, "include_module") || sp_streq(nm, "append_features"))) {
      for (int i = 0; i < ac; i++) {
        const char *an = nt_is_const_ref_kind(nt_kind(nt, av[i])) ? nt_str(nt, av[i], "name") : NULL;
        if (an) md_link(x, &x->includes, an, NULL, id);
        else md_link(x, NULL, NULL, &x->any_name, id);
      }
    }
    /* (in a class's own body: a `new`, `allocate` or `[]` of self, or self passed) */
    int hit = nm && (sp_streq(nm, "new") || sp_streq(nm, "allocate") || sp_streq(nm, "[]")) && (r < 0 || !nt_is_const_ref_kind(nt_kind(nt, r)));
    for (int i = 0; i < ac; i++) hit |= nt_kind(nt, av[i]) == NK_SelfNode;
    if (!hit) continue;
    for (int a = par[id]; a >= 0; a = par[a]) {
      if (nt_kind(nt, a) != NK_ClassNode) continue;
      int cp = class_def_path(nt, a);
      const char *kn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
      if (kn) md_link(x, &x->reach, kn, NULL, id);
    }
  }
  for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, k ? NK_ConstantPathNode : NK_ConstantReadNode, id) {
      const char *rn = nt_str(nt, id, "name");
      int up = par[id];
      /* (a class's own header, and the superclass of another's: a class declared, no object of it made) */
      if (!rn || (up >= 0 && nt_kind(nt, up) == NK_ClassNode && (nt_ref(nt, up, "constant_path") == id || nt_ref(nt, up, "superclass") == id))) continue;
      for (int depth = 0; depth < 64; depth++) {
        md_link(x, &x->reach, rn, NULL, id);
        const char *next;
        if (md_core_name(rn)) break;
        int hs = md_header_super(nt, rn, &next);
        if (hs < 0) md_link(x, NULL, NULL, &x->any_class, id);
        if (hs <= 0 || !next) break;
        rn = next;
      }
    }
  return x;
}
/* May one of the sites linked from `head` run before the guard? */
static int md_links_run(Compiler *c, const int *par, int head, LoadPoint before_p) {
  for (int i = head; i; i = md_idx(c->nt)->link[i - 1].next) {
    int id = md_idx(c->nt)->link[i - 1].node, def = -1;
    int rr = md_site_runs(c, par, id, before_p, &def);
    if (rr == 1 || (rr == 2 && md_reach_def_called(c, par, id, before_p))) return 1;
  }
  return 0;
}
static int md_class_reached_before(Compiler *c, const int *par, const char *cn, LoadPoint before_p) {
  /* (a def of a core class or of Object, BasicObject, Kernel, Module, Class, Comparable or Enumerable runs on a value of
     any class of the program, a class reference among them: every object is an Object) */
  if (md_core_name(cn) || sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || sp_streq(cn, "Kernel") ||
      sp_streq(cn, "Module") || sp_streq(cn, "Class") || sp_streq(cn, "Comparable") || sp_streq(cn, "Enumerable")) return 1;
  const MdIdx *x = md_reach_index(c->nt, par);
  return md_links_run(c, par, x->any_class, before_p) || md_links_run(c, par, sp_strint_get(&x->reach, cn, 0), before_p);
}
/* May def d have a receiver to be called on where the load has reached before_p? A def of a class: an object of it (or
   the class, for a `def self.`) the program reaches before the guard (md_class_reached_before). 1 for a def of any other
   owner (Object's, main's, a module's). */
static int md_owner_reached_before(Compiler *c, const int *par, int d, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  int up = par[d], own = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? par[up] : -1;
  if (own < 0 || nt_ref(nt, own, "body") != up) return 1;
  if (nt_kind(nt, own) == NK_ModuleNode) {
    /* (a module's def: on an object of a class that includes it in its own body, or one that extends or includes it
       another way, which is not told) */
    int mp = nt_ref(nt, own, "constant_path");
    const char *mn = mp >= 0 ? nt_str(nt, mp, "name") : NULL;
    if (!mn || md_const_rebound(nt, mn)) return 1;
    const MdIdx *x = md_reach_index(nt, par);
    if (x->any_name) return 1;
    for (int i = sp_strint_get(&x->includes, mn, 0); i; i = md_idx(nt)->link[i - 1].next) {
      int id = md_idx(nt)->link[i - 1].node;
      const char *nm = nt_str(nt, id, "name");
      int st = par[id], k = st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? par[st] : -1;
      if (nt_ref(nt, id, "receiver") >= 0 || sp_streq(nm, "extend") || k < 0 || nt_kind(nt, k) != NK_ClassNode ||
          nt_ref(nt, k, "body") != st) return 1;
      int kp = class_def_path(nt, k);
      const char *kn = kp >= 0 ? nt_str(nt, kp, "name") : NULL;
      if (!kn || md_class_reached_before(c, par, kn, before_p)) return 1;
    }
    return 0;
  }
  if (nt_kind(nt, own) != NK_ClassNode) return 1;
  int cp = class_def_path(nt, own);
  const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  return !cn || md_const_rebound(nt, cn) || md_class_reached_before(c, par, cn, before_p);
}
/* Is node n a send of a name the run computes whose receiver can be the class target (its ruby name) only where a site
   before the guard reaches it (md_class_reached_before)? Not a def written in the class's own body. */
static int md_send_cannot_reach(Compiler *c, const int *par, int n, const char *target, LoadPoint before_p) {
  if (!target || !*target) return 0;
  const NodeTable *nt = c->nt;
  const char *leaf = strrchr(target, ':');
  leaf = leaf ? leaf + 1 : target;
  /* (a class below a core class or Object has its singleton and instance methods changed through those: any send reaches) */
  { const char *cur = leaf;
    for (int depth = 0; depth < 64; depth++) {
      const char *next;
      if (md_core_name(cur)) return 0;
      if (md_header_super(nt, cur, &next) <= 0) return 0;
      if (!next) break;
      cur = next;
    }
  }
  for (int a = par[n]; a >= 0; a = par[a]) {
    if (nt_kind(nt, a) != NK_ClassNode) continue;
    int cp = class_def_path(nt, a);
    const char *kn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (kn && sp_streq(kn, leaf)) return 0;
  }
  return !md_class_reached_before(c, par, leaf, before_p);
}
/* The sites of one run of the walk: a `new` call adds one for each of the
   defs it may reach that no earlier call has added for good. */
typedef struct {
  Compiler *c; const int *par; LoadPoint before_p;
  const MdIdx *x;
  int call, runs, def, got;   /* (the `new` call, when it runs, and whether that was asked) */
  unsigned char *done;        /* each mm entry: added as run at load */
  int all_done, named_done;
} MdNews;

/* The entry i of x->mm as one the call now asked about may reach; 0 where
   the call does not run before the guard. */
static int md_news_take(MdNews *w, int i) {
  if (!w->got) { w->got = 1; w->def = -1; w->runs = md_site_runs(w->c, w->par, w->call, w->before_p, &w->def); }
  return w->runs && !w->done[i];
}

/* Can the def that node n stands in not have been called before the guard
   at before_p? A def's body runs only where something calls the def's name:
   a call of the name, a Symbol or String of the name (a send, a Method, an
   alias, `&:name`), a send or a Method of a name the run computes, a `&`
   argument that may be a Symbol, code given as a String, or Ruby itself for
   a name it calls (md_name_ruby_calls). Each such site counts where it may
   run before the guard: at load ahead of it, in a block's or a lambda's
   body made ahead of it, or in a def that may itself have been called.
   minitest's assert_operator, `o1.__send__(op, o2)`, is defined before a
   library's class body and called by tests defined after it. */
static const MdWalk *md_walk(Compiler *c, const int *par, int no_obj, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  MdIdx *x = md_idx(nt);
  for (int i = 0; i < x->walk_n; i++) {
    const MdWalk *w = &x->walk[i];
    if (w->no_obj == no_obj && w->before.region == before_p.region && w->before.seq == before_p.seq && w->before.node == before_p.node) return w;
  }
  /* (the sites of the program, each with when it runs and the name it calls;
     tag 1: constant read marking class live, tag 2: all classes live) */
  typedef struct { int node, runs, def; unsigned char tag; const char *name, *via; } Site;   /* (via: the alias whose call this is) */
  Site *st = NULL; int ns = 0, cap = 0;
  MdNews nw = { c, par, before_p, NULL, -1, 0, -1, 0, NULL, 0, 0 };
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = NULL;
    int any = 0;
    unsigned char tag = 0;
    if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
      /* Skip the class/module header's own constant_path (defining a class does not instantiate it). */
      int up = par[id];
      if (up >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, up)) && class_def_path(nt, up) == id) continue;
      /* Also skip a superclass constant_path (propagated from subclass liveness below). */
      if (up >= 0 && nt_kind(nt, up) == NK_ClassNode && nt_ref(nt, up, "superclass") == id) {
        const char *subn = md_def_leaf(nt, up);
        const char *supn = nt_str(nt, id, "name");
        if (subn && supn) {
          if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
          st[ns++] = (Site){ id, 5, -1, 1, supn, subn };
        }
        continue;
      }
      nm = nt_str(nt, id, "name");
      if (!nm) continue;
      tag = 1;
    }
    else if (k == NK_ClassNode) {
      /* A class with a non-constant superclass (`class Sub < expr`) marks all
         classes live if the subclass becomes live. */
      int sc = nt_ref(nt, id, "superclass");
      if (sc >= 0 && !nt_is_const_ref_kind(nt_kind(nt, sc))) {
        const char *subn = md_def_leaf(nt, id);
        if (subn) {
          if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
          st[ns++] = (Site){ id, 5, -1, 2, NULL, subn };
        }
      }
      continue;
    }
    else if (k == NK_CallNode) {
      nm = nt_str(nt, id, "name");
      if (!nm) continue;
      int ac = 0;
      const int *av = nt_call_args(nt, id, &ac);
      NodeKind ak = ac >= 1 ? nt_kind(nt, av[0]) : NK_NilNode;
      int lit = ac >= 1 && (ak == NK_SymbolNode || ak == NK_StringNode);
      if ((is_send_family(nm) || is_method_object_maker(nm)) && !lit) any = 1;
      /* Reflection / deserialization / const_get may instantiate a class without naming its constant. */
      if (sp_streq(nm, "const_get") || sp_streq(nm, "each_object") || sp_streq(nm, "subclasses") ||
          sp_streq(nm, "descendants") || sp_streq(nm, "load") || sp_streq(nm, "restore")) {
        int def2 = -1, runs2 = md_site_runs(c, par, id, before_p, &def2);
        if (runs2) {
          if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
          st[ns++] = (Site){ id, runs2, def2, 2, NULL, NULL };
        }
      }
      /* Receiverless/self `new` or `allocate` directly in a class body instantiates that class. */
      if ((sp_streq(nm, "new") || sp_streq(nm, "allocate")) &&
          (nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode)) {
        const char *own_c = md_class_body_self(nt, par, id, 0);
        if (own_c) {
          int def2 = -1, runs2 = md_site_runs(c, par, id, before_p, &def2);
          if (runs2) {
            if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
            st[ns++] = (Site){ id, runs2, def2, 1, own_c, NULL };
          }
        }
      }
      /* (`%w(a b).each { |x| o.public_send(x) }`: the list's names, each a site here) */
      if (any && is_send_family(nm) && ac == 1 && ak == NK_LocalVariableReadNode && nt_int(nt, av[0], "depth", 0) == 0) {
        int blk = par[id];
        while (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode && nt_kind(nt, blk) != NK_DefNode && nt_kind(nt, blk) != NK_LambdaNode) blk = par[blk];
        int ec = par[blk >= 0 ? blk : id], rcv = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && ec >= 0 && nt_kind(nt, ec) == NK_CallNode ? nt_ref(nt, ec, "receiver") : -1;
        const char *pn = rcv >= 0 && nt_name_is(nt, ec, SYM_EACH) ? block_param_name(c, blk, 0) : NULL;
        int en = 0, ok = pn && !block_param_name(c, blk, 1) && sp_streq(pn, nt_str(nt, av[0], "name")) && nt_kind(nt, rcv) == NK_ArrayNode &&
                         !lr_local_written(nt, nt_ref(nt, blk, "body"), pn);
        const int *el = ok ? nt_arr(nt, rcv, "elements", &en) : NULL;
        for (int i = 0; i < en && ok; i++) ok = nt_kind(nt, el[i]) == NK_SymbolNode || nt_kind(nt, el[i]) == NK_StringNode;
        if (ok && en > 0) {
          int def = -1, runs = md_site_runs(c, par, id, before_p, &def);
          for (int i = 0; i < en && runs; i++) {
            const char *xn = nt_str(nt, el[i], nt_kind(nt, el[i]) == NK_SymbolNode ? "value" : "content");
            if (!xn) { ok = 0; break; }
            if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
            st[ns++] = (Site){ id, runs, def, 0, xn, NULL };
          }
          if (ok) continue;
        }
      }
      if (is_code_eval_name(nm) && ac >= 1) any = 1;
      /* (`new` and `allocate` make an object Ruby calls method_missing, respond_to_missing? and respond_to? on, of the class
         whose def it is: a site of those names where the receiver may be that class or a subclass) */
      if (sp_streq(nm, "new") || sp_streq(nm, "allocate")) {
        if (!nw.x) {
          nw.x = md_mm_index(nt, par);
          nw.done = sp_xcalloc((size_t)nw.x->mm_n + 1, 1);
        }
        nw.call = id; nw.got = 0;
        int r = nt_ref(nt, id, "receiver");
        const char *rn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
        /* (the classes the receiver is or is below; all of them where that cannot be told, and for a receiver that is no
           constant, those the program names) */
        int all = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) && (!rn || sp_streq(rn, "Class"));
        for (int depth = 0; rn && !all && nw.x->mm_n; depth++) {
          for (int i = sp_strint_get(&nw.x->mm_head, rn, 0) - 1; i >= 0; i = nw.x->mm[i].next) {
            if (!md_news_take(&nw, i)) continue;
            if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
            st[ns++] = (Site){ id, nw.runs, nw.def, 0, nw.x->mm[i].key, NULL };
            nw.done[i] = nw.runs == 1;
          }
          const char *next;
          if (md_core_name(rn)) break;
          if (depth >= 63 || md_header_super(nt, rn, &next) <= 0) { all = 1; break; }
          rn = next;
        }
        int named = !rn && !all && !(r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)));
        if ((all && !nw.all_done) || (named && !nw.named_done && !nw.all_done)) {
          for (int i = 0; i < nw.x->mm_n; i++) {
            const char *mc = strchr(nw.x->mm[i].key, '@') + 1;
            if (named && !nw.x->reflect && !sp_strint_get(&nw.x->named, mc, 0)) continue;
            if (!md_news_take(&nw, i)) continue;
            if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
            st[ns++] = (Site){ id, nw.runs, nw.def, 0, nw.x->mm[i].key, NULL };
            nw.done[i] = nw.runs == 1;
          }
          if (nw.got && nw.runs == 1) { if (all) nw.all_done = 1; else nw.named_done = 1; }
        }
      }
      if (sp_streq(nm, "to_proc")) any = 1;   /* (a Symbol's, of a name the run made) */
      /* (`alias_method :new, :old`: a call of new is a call of old) */
      if (sp_streq(nm, "alias_method") && ac == 2) {
        NodeKind bk = nt_kind(nt, av[1]);
        if (!lit || (bk != NK_SymbolNode && bk != NK_StringNode)) any = 1;
        else {
          if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
          st[ns++] = (Site){ id, 4, -1, 0, nt_str(nt, av[1], bk == NK_SymbolNode ? "value" : "content"),
                             nt_str(nt, av[0], ak == NK_SymbolNode ? "value" : "content") };
          continue;
        }
      }
    }
    /* (`o.x += 1`, `o.x ||= 1`, `o.x, y = ...`: the reader's and the writer's calls) */
    else if (k == NK_CallOperatorWriteNode || k == NK_CallOrWriteNode || k == NK_CallAndWriteNode || k == NK_CallTargetNode) {
      const char *rn = k == NK_CallTargetNode ? NULL : nt_str(nt, id, "name");
      nm = nt_str(nt, id, k == NK_CallTargetNode ? "name" : "write_name");
      if (rn) {
        int def = -1, runs = md_site_runs(c, par, id, before_p, &def);
        if (runs) {
          if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
          st[ns++] = (Site){ id, runs, def, 0, rn, NULL };
        }
      }
      if (!nm) continue;
    }
    else if (k == NK_SymbolNode || k == NK_StringNode) {
      nm = nt_str(nt, id, k == NK_SymbolNode ? "value" : "content");
      /* (an alias's two names are the alias's site) */
      int up = par[id], ac = 0;
      if (up >= 0 && nt_kind(nt, up) == NK_AliasMethodNode) continue;
      int ac_call = up >= 0 && nt_kind(nt, up) == NK_ArgumentsNode ? par[up] : -1;
      const int *av = ac_call >= 0 && nt_kind(nt, ac_call) == NK_CallNode && nt_name_is(nt, ac_call, SYM_ALIAS_METHOD)
                      ? nt_call_args(nt, ac_call, &ac) : NULL;
      if (av && ac == 2 && (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode) &&
          (nt_kind(nt, av[1]) == NK_SymbolNode || nt_kind(nt, av[1]) == NK_StringNode))
        continue;
    }
    else if (k == NK_InterpolatedSymbolNode || k == NK_XStringNode || k == NK_InterpolatedXStringNode) any = 1;
    else if (k == NK_BlockArgumentNode) {
      /* (`&:name` is the Symbol's; an expression provably a Proc or nil
         cannot invoke `Symbol#to_proc` on an unspelled method name) */
      int e = nt_ref(nt, id, "expression");
      NodeKind ek = e >= 0 ? nt_kind(nt, e) : NK_NilNode;
      if (e < 0 || ek == NK_SymbolNode || ek == NK_LambdaNode) continue;
      if (md_expr_is_proc_or_nil(c, par, e, 0)) continue;
      any = 1;
    }
    else if (k == NK_AliasMethodNode) {
      int on = nt_ref(nt, id, "old_name"), nn = nt_ref(nt, id, "new_name");
      if (on < 0 || nn < 0 || nt_kind(nt, on) != NK_SymbolNode || nt_kind(nt, nn) != NK_SymbolNode) any = 1;
      else {
        if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
        st[ns++] = (Site){ id, 4, -1, 0, nt_str(nt, on, "value"), nt_str(nt, nn, "value") };
        continue;
      }
    }
    else continue;
    if (!any && !nm) continue;   /* (a Symbol or String of a name may be sent: `o.public_send(:m)`) */
    if (any && no_obj && !(k == NK_CallNode && nm && is_code_eval_name(nm)) && k != NK_XStringNode && k != NK_InterpolatedXStringNode) continue;
    if (k == NK_CallNode && !any && sp_streq(nm, "at_exit")) continue;   /* (its block's sites are their own) */
    int def = -1, runs = md_site_runs(c, par, id, before_p, &def);
    if (!runs) continue;
    if (ns == cap) { cap = cap ? 2 * cap : 256; st = sp_xrealloc(st, sizeof *st * (size_t)cap); }
    st[ns++] = (Site){ id, runs, def, tag, any ? NULL : nm, NULL };
  }
  /* (the names that may be called before the guard, from the sites that may run) */
  SpStrIntMap called = { 0 };
  SpStrIntMap live_cls = { 0 };
  int unnamed = 0, ch = 1, all_cls_live = 0;
  while (ch) {
    ch = 0;
    for (int i = 0; i < ns; i++) {
      Site *s = &st[i];
      if (s->runs == 2) {
        const char *on = nt_str(nt, s->def, "name");
        const char *own_c = md_plain_class_inst_def_owner(nt, par, s->def);
        if (own_c && !all_cls_live && sp_strint_get(&live_cls, own_c, 0) == 0) continue;
        const char *mmc = md_mm_class(nt, par, s->def);
        char mkey[300];
        if (mmc) snprintf(mkey, sizeof mkey, "%s@%s", on, mmc);
        if ((!md_def_ruby_calls(nt, par, s->def) || mmc) && sp_strint_get(&called, on, 0) == 0 && (!mmc || sp_strint_get(&called, mkey, 0) == 0)) continue;
        s->runs = 1;
      }
      if (s->runs == 4) {
        if (s->name && s->via && !md_name_ruby_calls(s->via) && sp_strint_get(&called, s->via, 0) == 0) continue;
        s->runs = 1;
      }
      if (s->runs == 5) {
        if (!all_cls_live && (!s->via || sp_strint_get(&live_cls, s->via, 0) == 0)) continue;
        s->runs = 1;
      }
      if (s->runs != 1) continue;
      s->runs = 3;   /* (counted) */
      if (s->tag == 1) {
        if (s->name && sp_strint_get(&live_cls, s->name, 0) == 0) { sp_strint_put_ref(&live_cls, s->name, 1, 128); ch = 1; }
        continue;
      }
      if (s->tag == 2) {
        if (!all_cls_live) { all_cls_live = 1; ch = 1; }
        continue;
      }
      if (!s->name) { unnamed = 1; continue; }
      if (sp_strint_get(&called, s->name, 0) == 0) { sp_strint_put_ref(&called, s->name, 1, 256); ch = 1; }
    }
  }
  sp_strint_free_refs(&live_cls);
  free(nw.done);
  free(st);
  if (x->walk_n == x->walk_cap) { x->walk_cap = x->walk_cap ? 2 * x->walk_cap : 8; x->walk = sp_xrealloc(x->walk, sizeof *x->walk * (size_t)x->walk_cap); }
  x->walk[x->walk_n] = (MdWalk){ before_p, no_obj, unnamed, called };
  return &x->walk[x->walk_n++];
}
static int md_def_not_called_before(Compiler *c, const int *par, int n, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  int d0 = -1;
  if (md_site_runs(c, par, n, before_p, &d0) != 2) return 0;
  const char *dn = nt_str(nt, d0, "name");
  if (md_def_ruby_calls(nt, par, d0) && !md_mm_class(nt, par, d0)) return 0;
  /* (a program's own at_exit may run its block at once) */
  MdIdx *x = md_idx(nt);
  if (!x->at_exit_made) {
    x->at_exit_made = 1;
    NT_FOREACH_KIND(nt, NK_DefNode, d) if (sp_streq(nt_str(nt, d, "name") ? nt_str(nt, d, "name") : "", "at_exit")) x->at_exit = 1;
    NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (sp_streq(nt_str(nt, y, "value") ? nt_str(nt, y, "value") : "", "at_exit")) x->at_exit = 1;
  }
  if (x->at_exit) return 0;
  /* (a send of a name the run computes calls the def only on a receiver of its class: none reached before the guard) */
  int no_obj = !md_owner_reached_before(c, par, d0, before_p);
  const MdWalk *w = md_walk(c, par, no_obj, before_p);
  return !w->unnamed && !(dn && sp_strint_get(&w->called, dn, 0));
}

/* May a `method`/`public_method`/`singleton_method` call reachable before
   `before_p` create a Method object for a builtin class mutator (so that a
   0-arg `class_eval(&m)` / `module_eval(&m)` / `instance_eval(&m)` could
   invoke e.g. `Target.include(Mod)` without a direct AST mutator call)? */
static int md_has_pending_mutator_method_obj(Compiler *c, const int *par, LoadPoint before_p) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *kn = nt_str(nt, k, "name");
    if (!kn || !is_method_object_maker(kn) || md_late(c, par, k, before_p)) continue;
    int ac = 0;
    const int *av = nt_call_args(nt, k, &ac);
    const char *sn = ac >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value")
                   : ac >= 1 && nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    int mut = !sn || is_send_family(sn) || is_mixin_call(sn) || is_code_eval_name(sn) ||
              is_define_method_name(sn) || sp_streq(sn, "define_singleton_method") ||
              is_alias_method_name(sn) || sp_streq(sn, "remove_method") || sp_streq(sn, "undef_method") ||
              visibility_of_name(sn) > 0 || is_attr_name(sn);
    if (mut && !md_def_not_called_before(c, par, k, before_p)) return 1;
  }
  return 0;
}

int md_has_pending_body_mutator(Compiler *c, const char *m, const char *pred,
                                LoadPoint before_p, const char *target) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int mut_method_obj = -1;
  const char *base_buf = NULL;
  const char *base = (base_buf = setter_base(m)) != NULL ? base_buf : NULL;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (!dn) continue;
    int hit = (nt_ref(nt, d, "receiver") < 0 && sp_streq(dn, m)) || (pred && sp_streq(dn, pred));
    if (hit && md_in_deferred_body_before(c, nt, par, d, before_p)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    if (!md_in_deferred_body_before(c, nt, par, u, before_p)) continue;
    int un = 0;
    const int *uv = nt_arr(nt, u, "names", &un);
    for (int i = 0; i < un; i++) {
      const char *nm = nt_str(nt, uv[i], "value");
      if (!nm || sp_streq(nm, m) || (pred && sp_streq(nm, pred))) return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, al) {
    if (!md_in_deferred_body_before(c, nt, par, al, before_p)) continue;
    int nn = nt_ref(nt, al, "new_name");
    const char *nm = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (!nm || sp_streq(nm, m) || (pred && sp_streq(nm, pred))) return 1;
  }
  /* A send of a name the run gives never takes a builtin class's own method away: undef_method, remove_method, a
     visibility word, a class_eval, a mixin and define_singleton_method sent so to one raise at the send. */
  const int own = target && is_builtin_class_name(target) && core_method_vis(target, m, 1, NULL) > 0;
  /* (but in a def nothing can have called before the guard, md_def_not_called_before) */
#define MD_PENDING(call) { if (!md_def_not_called_before(c, par, call, before_p)) { return 1; } continue; }
#define MD_PENDING_SEND(call) { if (own || md_send_cannot_reach(c, par, call, target, before_p)) continue; MD_PENDING(call); }
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !md_in_deferred_body_before(c, nt, par, call, before_p)) continue;
    int ac = 0;
    const int *av = nt_call_args(nt, call, &ac);
    if ((sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval") || sp_streq(cn, "instance_eval") ||
         sp_streq(cn, "class_exec") || sp_streq(cn, "module_exec") || sp_streq(cn, "instance_exec")) &&
        nt_ref(nt, call, "block") >= 0 && nt_kind(nt, nt_ref(nt, call, "block")) == NK_BlockArgumentNode) {
      if (ac > 0) MD_PENDING(call);
      if (sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval") || sp_streq(cn, "instance_eval")) {
        if (mut_method_obj < 0) mut_method_obj = md_has_pending_mutator_method_obj(c, par, before_p);
        if (mut_method_obj) MD_PENDING(call);
      }
      continue;
    }
    if (is_send_family(cn)) {
      if (md_send_on_plain_instance(nt, par, call)) continue;
      if (ac < 1) MD_PENDING_SEND(call);
      NodeKind ak = nt_kind(nt, av[0]);
      const char *sn = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
                     : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (sn) {
        if (is_send_family(sn) || md_mutator_may_hit(nt, sn, av + 1, ac - 1, m, base, pred)) MD_PENDING(call);
        continue;
      }
      if (ak == NK_InterpolatedStringNode || ak == NK_InterpolatedSymbolNode) {
        int blk = nt_ref(nt, call, "block");
        int has_blk_arg = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode;
        if (md_interp_send_may_hit(nt, av[0], av + 1, ac - 1, has_blk_arg, m, base, pred)) MD_PENDING_SEND(call);
        continue;
      }
      /* (a name the run time gives with nothing else, `t.send(m)`: no mutator above changes a method given no
         argument and no block, md_mutator_may_hit) */
      if (ac == 1 && nt_ref(nt, call, "block") < 0) continue;
      MD_PENDING_SEND(call);
    }
    if (md_extend_of_hook_param(nt, par, call)) continue;
    if (md_mutator_may_hit(nt, cn, av, ac, m, base, pred) &&
        md_call_may_reach(c, par, call, target, before_p))
      MD_PENDING(call);
  }
#undef MD_PENDING
#undef MD_PENDING_SEND
  return 0;
}

/* The names the program may define, alias, undefine, remove or change the visibility of (md_pred_defined_in_ast),
   read once over the table and then over the nodes appended since, while no edit touches a node it read
   (nt_mdx_watch): names, the literal ones; any, a site that may name any method (a name only the run gives); send, a
   send of a name only the run gives, which reaches the names the program spells (desugar_dynamic_send), so a call that
   changes methods only where spelled, some literal is such a call's name */
static struct {
  const NodeTable *nt;
  uint64_t table;
  unsigned retype;
  int to;
  int any, send, spelled;
  SpStrSet names;
} md_ix;
/* Is nm a call that defines, copies, removes or hides a method it is given the name of? */
static int md_changer_name(const char *nm) {
  return nm && (is_define_method_name(nm) || sp_streq(nm, "define_singleton_method") || is_alias_method_name(nm) ||
                sp_streq(nm, "remove_method") || sp_streq(nm, "undef_method") || visibility_of_name(nm) > 0 ||
                class_method_vis_of_name(nm) > 0);
}
static void md_ix_free(const NodeTable *nt) {
  if (md_ix.nt == nt) {
    sp_strset_free_owned(&md_ix.names);
    memset(&md_ix, 0, sizeof md_ix);
  }
}
/* (an argument's names, as md_arg_may_match reads it with no base or predicate) */
static void md_ix_arg(const NodeTable *nt, int arg) {
  int ec = 0;
  const int *el = nt_kind(nt, arg) == NK_ArrayNode ? nt_arr(nt, arg, "elements", &ec) : NULL;
  for (int e = 0; e < (el ? ec : 1); e++) {
    int item = el ? el[e] : arg;
    NodeKind ik = nt_kind(nt, item);
    if (ik == NK_DefNode) {
      const char *dn = nt_str(nt, item, "name");
      if (dn && nt_ref(nt, item, "receiver") < 0) sp_strset_add_copy(&md_ix.names, dn, 64);
      continue;
    }
    const char *nm = ik == NK_SymbolNode ? nt_str(nt, item, "value")
                   : ik == NK_StringNode ? nt_str(nt, item, "content") : NULL;
    if (!nm) { md_ix.any = 1; return; }
    sp_strset_add_copy(&md_ix.names, nm, 64);
  }
}
static void md_ix_node(const NodeTable *nt, int id) {
  switch (nt_kind(nt, id)) {
  case NK_DefNode: {
    const char *dn = nt_str(nt, id, "name");
    if (dn) sp_strset_add_copy(&md_ix.names, dn, 64);
    return;
  }
  case NK_AliasMethodNode: {
    int nn = nt_ref(nt, id, "new_name");
    const char *nm = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (!nm) md_ix.any = 1;
    else sp_strset_add_copy(&md_ix.names, nm, 64);
    return;
  }
  case NK_UndefNode: {
    int un = 0;
    const int *uv = nt_arr(nt, id, "names", &un);
    for (int i = 0; i < un; i++) {
      const char *nm = nt_str(nt, uv[i], "value");
      if (!nm) md_ix.any = 1;
      else sp_strset_add_copy(&md_ix.names, nm, 64);
    }
    return;
  }
  case NK_CallNode: {
    const char *cn = nt_str(nt, id, "name");
    if (!cn) return;
    int ac = 0;
    const int *av = nt_call_args(nt, id, &ac);
    if (is_define_method_name(cn) || sp_streq(cn, "define_singleton_method") || is_alias_method_name(cn)) {
      if (ac >= 1) md_ix_arg(nt, av[0]);
    } else if (sp_streq(cn, "remove_method") || sp_streq(cn, "undef_method") ||
               visibility_of_name(cn) > 0 || class_method_vis_of_name(cn) > 0) {
      for (int i = 0; i < ac; i++) md_ix_arg(nt, av[i]);
    } else if (is_send_family(cn) && ac >= 1) {
      const char *sn = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value")
                     : nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (!sn) { md_ix.send = 1; return; }
      if (is_send_family(sn) || md_changer_name(sn))
        for (int i = 1; i < ac; i++) md_ix_arg(nt, av[i]);
    }
    return;
  }
  case NK_SymbolNode: case NK_StringNode: {
    const char *v = nt_str(nt, id, nt_kind(nt, id) == NK_SymbolNode ? "value" : "content");
    if (md_changer_name(v) || is_send_family(v)) md_ix.spelled = 1;
    return;
  }
  default:
    return;
  }
}
int md_pred_defined_in_ast(const NodeTable *nt, const char *pred) {
  if (!nt || !pred) return 0;
  NodeTable *w = (NodeTable *)nt;
  int from = md_ix.to;
  if (md_ix.nt != nt || md_ix.table != nt->sym_table_id || md_ix.retype != nt->kind_retype_ver || nt->mdx_touched ||
      nt->mdx_mark != md_ix.to || nt->count < md_ix.to) {
    sp_strset_clear_owned(&md_ix.names);
    md_ix.nt = nt, md_ix.table = nt->sym_table_id, md_ix.retype = nt->kind_retype_ver;
    md_ix.any = md_ix.send = md_ix.spelled = 0;
    from = 0;
  }
  for (int id = from; id < nt->count; id++) md_ix_node(nt, id);
  md_ix.to = nt->count;
  nt_mdx_watch(w);
  return md_ix.any || (md_ix.send && md_ix.spelled) || sp_strset_has(&md_ix.names, pred);
}
/* Does the runtime give class or module k, or one above it, an exception
   class nm that no source of the program writes (JSON::ParserError, which
   `include JSON` lets a module reach under its own name)? `seen` holds, per
   class, one more than the least depth the search entered it at (0: not
   yet): a class met again no nearer is not searched again, since modules
   that each include several of the ones before them are reached by a
   number of routes that grows with every link. */
static int class_reaches_runtime_exc_from(Compiler *c, int k, const char *nm, int depth, int *seen, char *out, size_t on) {
  if (k < 0 || k >= c->nclasses || depth > 32) return 0;
  if (seen[k] && seen[k] <= depth + 1) return 0;
  seen[k] = depth + 1;
  const ClassInfo *ki = &c->classes[k];
  const char *rn = class_ruby_name(c, k);
  char qn[256];
  if (rn && snprintf(qn, sizeof qn, "%s::%s", rn, nm) < (int)sizeof qn && is_builtin_exception_name(qn)) {
    if (out) snprintf(out, on, "%s", qn);
    return 1;
  }
  if (class_reaches_runtime_exc_from(c, ki->parent, nm, depth + 1, seen, out, on)) return 1;
  /* (a builtin module included by its name, Errno or Math) */
  for (int i = 0; i < ki->nincluded_mod_names; i++)
    if (ki->included_mod_names[i] && snprintf(qn, sizeof qn, "%s::%s", ki->included_mod_names[i], nm) < (int)sizeof qn &&
        is_builtin_exception_name(qn)) {
      if (out) snprintf(out, on, "%s", qn);
      return 1;
    }
  for (int i = 0; i < ki->nincluded_mods; i++)
    if (class_reaches_runtime_exc_from(c, ki->included_mods[i], nm, depth + 1, seen, out, on)) return 1;
  for (int i = 0; i < ki->nprepended_mods; i++)
    if (class_reaches_runtime_exc_from(c, ki->prepended_mods[i], nm, depth + 1, seen, out, on)) return 1;
  return 0;
}
/* ... and the name the runtime raises it under in out (when not NULL) */
int class_reaches_runtime_exc_named(Compiler *c, int k, const char *nm, char *out, size_t on) {
  int *seen = calloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), sizeof *seen);
  if (!seen) return 1;   /* unknown: keep the match by name */
  int r = class_reaches_runtime_exc_from(c, k, nm, 0, seen, out, on);
  free(seen);
  return r;
}

/* Positional arity excludes declared keyword parameters, which are stored in
   the same pnames[] array as positional parameters. This matters when an
   anonymous `*` from a forwarding wrapper is expanded into a fixed callee:
   `def f(x, k:)` has one positional slot, not two. */
void positional_arity(Compiler *c, Scope *m, int *required, int *total) {
  int pn = m ? nt_ref(c->nt, m->def_node, "parameters") : -1;
  /* (a define_method's or define_singleton_method's list is its block's) */
  if (pn < 0 && m && m->nparams > 0 && nt_kind(c->nt, m->def_node) == NK_CallNode) {
    int bp = nt_ref(c->nt, nt_ref(c->nt, m->def_node, "block"), "parameters");
    if (nt_kind(c->nt, bp) == NK_BlockParametersNode) pn = nt_ref(c->nt, bp, "parameters");
  }
  if (pn >= 0) {
    int rn = 0, on = 0, postn = 0;
    nt_arr(c->nt, pn, "requireds", &rn);
    nt_arr(c->nt, pn, "optionals", &on);
    nt_arr(c->nt, pn, "posts", &postn);
    *required = rn + postn;
    *total = rn + on + postn;
    return;
  }
  *required = m ? m->nrequired : 0;
  *total = m ? m->nparams : 0;
}

/* (one id into v[0..n), once) */
static void mixin_set_add(int **v, int *n, int *cap, int x) {
  for (int i = 0; i < *n; i++)
    if ((*v)[i] == x) return;
  SP_VEC_ENSURE(*v, *cap, *n + 1, 8);
  (*v)[(*n)++] = x;
}
/* (cid's chain's own includes, as the load record holds them, and its prepends, into out; the program modules it
   includes or prepends are walked for theirs, each class or module once, seen: modules that share included modules
   (a diamond, or a cycle) would otherwise be walked once per path, a cost that doubles with each level of the shared
   chain) */
static void mixin_set_walk(Compiler *c, int cid, int **out, int *n, int *cap, int **seen, int *ns, int *scap) {
  if (cid < 0 || cid >= c->nclasses) return;
  for (int i = 0; i < *ns; i++)
    if ((*seen)[i] == cid) return;
  mixin_set_add(seen, ns, scap, cid);
  for (int cur = cid; cur >= 0 && cur < c->nclasses; cur = c->classes[cur].parent) {
    int nm = 0;
    const LrMixin *mx = elab_class_mixins(c, cur, &nm);
    for (int i = 0; i < nm; i++) {
      /* (a core module's id is negative; -1 is none) */
      int m = (mx[i].kind == LR_INCLUDE || mx[i].kind == LR_PREPEND) && !mx[i].cond ? elab_mixin_module(c, &mx[i]) : -1;
      if (m != -1) mixin_set_add(out, n, cap, m);
    }
    /* (an object's singleton class holds the modules the object extends as its includes, which no class body
       states and the load record does not hold: the ancestry table merges them the same way) */
    for (int m = 0; m < c->classes[cur].nincluded_mods; m++) {
      if (c->classes[cur].is_singleton_of) mixin_set_add(out, n, cap, c->classes[cur].included_mods[m]);
      mixin_set_walk(c, c->classes[cur].included_mods[m], out, n, cap, seen, ns, scap);
    }
    /* a prepended module brings the modules it includes too */
    for (int m = 0; m < c->classes[cur].nprepended_mods; m++) {
      int pm = c->classes[cur].prepended_mods[m];
      mixin_set_add(out, n, cap, pm);
      mixin_set_walk(c, pm, out, n, cap, seen, ns, scap);
    }
    if (c->classes[cur].parent == cur) break;
  }
}
/* See compiler.h. */
int class_mixin_set(Compiler *c, int cid, int **out, int *cap) {
  int n = 0, *seen = NULL, ns = 0, scap = 0;
  mixin_set_walk(c, cid, out, &n, cap, &seen, &ns, &scap);
  free(seen);
  return n;
}
/* See compiler.h. */
int mixin_set_has(const int *v, int n, int x) {
  for (int i = 0; i < n; i++)
    if (v[i] == x) return 1;
  return 0;
}
/* See compiler.h. */
int class_mixes_in(Compiler *c, int cid, int mod, int depth) {
  (void)depth;
  int *v = NULL, cap = 0, n = class_mixin_set(c, cid, &v, &cap), r = mixin_set_has(v, n, mod);
  free(v);
  return r;
}

/* Whether an instance of user class k is_a? user class or module `cid`:
   cid is k, a superclass of it, or a module k or a superclass includes,
   directly or through another module. The runtime class tests of a boxed
   value list the classes this answers yes for. */
int class_isa_user(Compiler *c, int k, int cid) {
  if (k == cid || is_descendant(c, k, cid)) return 1;
  return comp_class_is_module(c, &c->classes[cid]) && !comp_class_is_module(c, &c->classes[k]) &&
         class_mixes_in(c, k, cid, 0);
}

/* True when an array of kind `vt` is stored into a slot of another scalar
   array kind (Int, Float or String elements). Inference widens such a slot
   unless an --rbs seed pins it, so this is where a seeded slot meets an array
   of the wrong kind; the store converts through emit_unbox_text. */
int seeded_array_kind_mismatch(TyKind slot, TyKind vt) {
  if (!ty_is_prim_array(slot)) return 0;
  return vt != slot && (vt == TY_POLY_ARRAY || vt == TY_INT_ARRAY ||
                        vt == TY_FLOAT_ARRAY || vt == TY_STR_ARRAY);
}

/* The static Ruby class name of a scalar/container kind, for TypeError
   wording -- NULL for kinds a conversion arm already handles (poly, object,
   unknown) or that are legal in the slot. */
const char *conv_wrong_cls_name(TyKind t) {
  if (t == TY_INT || t == TY_BIGINT) return "Integer";
  if (t == TY_FLOAT) return "Float";
  if (t == TY_SYMBOL) return "Symbol";
  if (ty_is_string(t)) return "String";
  if (t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE || t == TY_TIME_RANGE || t == TY_OBJ_RANGE) return "Range";
  if (t == TY_TIME) return "Time";
  if (t == TY_REGEX) return "Regexp";
  if (t == TY_PROC) return "Proc";
  if (ty_is_array(t)) return "Array";
  if (ty_is_hash(t)) return "Hash";
  return NULL;
}

/* A String method's pattern or needle of this type raises TypeError whatever its value: the type is settled and is
   neither String nor Regexp. Inference and the emitters ask the same question. */
int ty_no_string_arg(TyKind t) {
  if (t == TY_REGEX || ty_is_untyped(t)) return 0;
  if (t == TY_NIL || t == TY_BOOL) return 1;
  return !ty_is_string(t) && conv_wrong_cls_name(t) != NULL;
}

/* conv_wrong_cls_name for a slot that takes a String, where a Rational and a Complex are wrong too (a numeric slot
   converts them, so the name above leaves them out) */
const char *conv_wrong_str_cls_name(TyKind t) {
  return t == TY_RATIONAL ? "Rational" : t == TY_COMPLEX ? "Complex" : conv_wrong_cls_name(t);
}

/* The Ruby class name a TypeError should name for any settled static kind:
   the scalar and container names above, "nil" for nil, and a user class by
   its own name. NULL only where the kind is not settled (poly, unknown). */
const char *conv_cls_name_of(Compiler *c, TyKind t) {
  if (t == TY_NIL) return "nil";
  if (ty_is_object(t)) return class_ruby_name(c, ty_object_class(t));
  return conv_wrong_cls_name(t);
}

unsigned char program_bsub_flags(Compiler *c) {
  if (!c->has_arysub) return 0;
  unsigned shape = comp_class_shape_gen();
  if (c->bsub_ncls == c->nclasses + 1 && c->bsub_shape == shape) return c->bsub_flags;
  unsigned char f = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].ary_root <= 0) continue;
    if (c->classes[k].ary_hash) f |= 1;
    if (c->classes[k].ary_str) f |= 2;
    if (c->classes[k].ary_time) f |= 4;
    if (c->classes[k].ary_range) f |= 8;
  }
  c->bsub_ncls = c->nclasses + 1;
  c->bsub_shape = shape;
  c->bsub_flags = f;
  return f;
}
int program_has_strsub(Compiler *c) { return (program_bsub_flags(c) & 2) != 0; }
int program_has_timesub(Compiler *c) { return (program_bsub_flags(c) & 4) != 0; }
int program_has_rangesub(Compiler *c) { return (program_bsub_flags(c) & 8) != 0; }

/* ---- The keyword ArgumentErrors, one builder beside the arity one ----
   CRuby names the keywords a call gets wrong in one message each way
   (argument_kw_error, vm_args.c): "missing keyword: :a" / "missing
   keywords: :a, :b" for the required ones the call leaves out, and then
   "unknown keyword(s): ..." for the keys naming no parameter, every one as
   its #inspect writes it. `names` is that list, joined by ", ". The run
   time spells the same through sp_raise_kw_error. */
void kw_error_message(char *out, size_t n, const char *kind, int count, const char *names) {
  snprintf(out, n, "%s keyword%s: %s", kind, count > 1 ? "s" : "", names);
}
/* kw_key_again is defined in node_table.c. */
/* Appends one name, already inspected, to such a list. */
void kw_names_add(char *list, size_t n, int *count, const char *inspected) {
  size_t l = strlen(list);
  if (l < n) snprintf(list + l, n - l, "%s%s", *count ? ", " : "", inspected);
  (*count)++;
}
/* A literal key as #inspect writes it: a Symbol `:name`, quoted where the
   name is no identifier (`:"a b"`), a String quoted, with the escapes
   String#inspect makes. */
void kw_key_inspect(const char *kn, int is_sym, char *out, size_t n) {
  kw_key_inspect_n(kn, strlen(kn), is_sym, out, n);
}
/* ...of `len` bytes: a key with a NUL byte (`:"half\x00x"`) */
void kw_key_inspect_n(const char *kn, size_t len, int is_sym, char *out, size_t n) {
  size_t o = 0;
  int quote = !is_sym || strlen(kn) != len || !sp_sym_simple_text_p(kn);
  /* (a Symbol no quote goes around is its text, which no escape is in: most keys, asked at every call's layout) */
  if (!quote && len + 2 <= n) {
    out[0] = ':';
    memcpy(out + 1, kn, len + 1);
    return;
  }
  o += (size_t)snprintf(out + o, n - o, "%s%s", is_sym ? ":" : "", quote ? "\"" : "");
  const unsigned char *end = (const unsigned char *)kn + len;
  int unicode = !is_sym;
  for (size_t i = 0; i < len && !unicode; i++) unicode = (unsigned char)kn[i] >= 0x80;
  for (const unsigned char *p = (const unsigned char *)kn; p < end && o < n; p++) {
    const char *esc = NULL; char hx[8];
    switch (*p) {
      case '"': esc = quote ? "\\\"" : NULL; break;
      case '\\': esc = quote ? "\\\\" : NULL; break;
      case '\n': esc = "\\n"; break;
      case '\t': esc = "\\t"; break;
      case '\r': esc = "\\r"; break;
      case '\f': esc = "\\f"; break;
      case '\v': esc = "\\v"; break;
      case '\b': esc = "\\b"; break;
      case '\a': esc = "\\a"; break;
      case 0x1b: esc = "\\e"; break;
      case '#': esc = (p[1] == '{' || p[1] == '$' || p[1] == '@') ? "\\#" : NULL; break;
      default:   /* (an all-ASCII Symbol is US-ASCII, a String or any other Symbol Unicode) */
        if (*p < 0x20 || *p == 0x7f) { snprintf(hx, sizeof hx, unicode ? "\\u%04X" : "\\x%02X", *p); esc = hx; }
    }
    if (esc) o += (size_t)snprintf(out + o, n - o, "%s", esc);
    else out[o++] = (char)*p;
  }
  if (o < n) snprintf(out + o, n - o, "%s", quote ? "\"" : "");
  else out[n - 1] = 0;
}

/* Is receiver r self: `self`, or the `__self` parameter that stands for it
   in a scalar reopening copy? */
int an_recv_reads_self(const NodeTable *nt, int r) {
  if (nt_kind(nt, r) == NK_SelfNode) return 1;
  const char *rn = nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
  return rn && sp_streq(rn, "__self");
}
/* Does call id reach a method whatever its visibility: a call on self, a
   send, a dispatch arm, or one the desugars let through? (A public_send,
   stamped vis_enforce, is asked by its callers on its own.) */
int an_call_vis_exempt(const NodeTable *nt, int id, int recv) {
  return an_recv_reads_self(nt, recv) || nt_int(nt, id, "self_call", 0) || nt_send_blind(nt, id) ||
         nt_int(nt, id, "dyn_arm", 0) || nt_ignore_visibility(nt, id);
}

/* See analyze.h. */
int dedit_call_vis_exempt(const NodeTable *nt, int id) {
  return !nt_vis_enforce(nt, id) && an_call_vis_exempt(nt, id, nt_ref(nt, id, "receiver"));
}

/* Literal names belong to the load record. Only visibility accepts
   an array of names. An empty array keeps its ordinary array result. */
static int dedit_runtime_names(const NodeTable *nt, const int *av, int an, int vis) {
  int dynamic = 0;
  for (int i = 0; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_SplatNode) return vis && an == 1 && nt_ref(nt, av[i], "expression") >= 0;
    if (k == NK_KeywordHashNode || k == NK_BlockArgumentNode) return 0;
    if (k == NK_ArrayNode) {
      if (!vis) return 0;
      int n;
      const int *el = nt_arr(nt, av[i], "elements", &n);
      if (!n) return 0;
      for (int j = 0; j < n; j++)
        if (!nt_is_str_or_sym_kind(nt_kind(nt, el[j]))) dynamic = 1;
    }
    else if (!nt_is_str_or_sym_kind(k) && k != NK_DefNode) dynamic = 1;
  }
  return dynamic;
}

/* Which edit has a name supplied at run time? Inference asks for the
   result before the value-origin walk can decide whether the program
   supports every possible name. */
int dedit_shape(Compiler *c, int id, const char *cn) {
  const NodeTable *nt = c->nt;
  if (!cn) return 0;
  int kind = is_remove_method_name(cn) ? DEDIT_REMOVE : is_undef_method_name(cn) ? DEDIT_UNDEF
           : visibility_of_name(cn) > BVIS_MODULE_FUNCTION ? DEDIT_VIS : is_alias_method_name(cn) ? DEDIT_ALIAS
           : is_define_method_name(cn) ? DEDIT_SDEF : sp_streq(cn, "send") || sp_streq(cn, "__send__") ? DEDIT_VIS : 0;
  if (!kind) return 0;
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
  if (kind == DEDIT_SDEF) {
    /* (on the class's singleton class, `singleton_class` read on self, with a literal block for the body) */
    if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || !nt_name_is(nt, recv, SYM_SINGLETON_CLASS) ||
        nt_ref(nt, recv, "block") >= 0 || nt_ref(nt, recv, "arguments") >= 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode)
      return 0;
    recv = nt_ref(nt, recv, "receiver");
  }
  else if (blk >= 0) return 0;
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an < 1 || !av) return 0;
  int send = kind == DEDIT_VIS && is_send_family(cn);
  if ((kind == DEDIT_ALIAS || send) && an != 2) return 0;
  if (kind == DEDIT_SDEF && an != 1) return 0;
  if (!dedit_runtime_names(nt, av, an, kind == DEDIT_VIS && !send)) return 0;
  const Scope *s = comp_scope_of(c, id);
  if (!s || !s->is_cmethod || s->class_id < 0) return 0;
  return kind;
}

int dedit_edit_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *name = nt_str(nt, id, "name");
  int kind = dedit_shape(c, id, name);
  if (!kind || kind == DEDIT_SDEF) return kind;
  int an;
  const int *av = nt_call_args(nt, id, &an);
  /* The edit log supports at most 64 arguments. That implementation
     limit must not change the inferred Ruby result. */
  if (an > 64) return 0;
  if (kind == DEDIT_VIS) {
    if (!is_send_family(name)) return kind;
    return !nt_is_str_or_sym_kind(nt_kind(nt, av[0])) && dedit_vis_values(c, av[0]) ? kind : 0;
  }
  /* a name no literal of the program spells (an interpolation, a method's
     result): which methods it may take away is not known at compile time,
     and the undef is refused as master refuses it (a dynamic send's
     reading of its name, an_send_name_is_computed). A singleton method's
     name is read where the code is written (dedit_sdef_unsupported); a
     visibility edit takes any name, as every site it may close reads the
     log by the name it calls (dedit_settle). A slice (`n[2..]`, `$1`) is
     taken: the log reads its name as the edit runs. So is an element of a
     list a block walks. */
  int computed = 0, held = c->send_slices_read, held_lists = c->send_lists_read;
  c->send_slices_read = c->send_lists_read = 1;
  for (int i = 0; i < an && !computed; i++)
    computed = !nt_is_str_or_sym_kind(nt_kind(nt, av[i])) && an_send_name_is_computed(c, av[i]);
  c->send_slices_read = held;
  c->send_lists_read = held_lists;
  if (computed) return 0;
  return kind;
}
/* The values node v may hold, each one of the visibility names (public,
   private, protected): a literal, a conditional among them, a local each
   write of which in its scope gives them (not a parameter), or the answer
   of the method the call plan binds a call to, whose body's values and
   returns give them. */
typedef struct { Compiler *c; int words; } DeditVisWalk;
static VoAction dedit_vis_node(VoWalk *w, int n, int depth, void *ud) {
  DeditVisWalk *vw = ud;
  Compiler *c = vw->c;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SymbolNode || k == NK_StringNode) {
    const char *v = nt_str(nt, n, k == NK_SymbolNode ? "value" : "content");
    int vis = visibility_of_name(v);
    vw->words |= 1 << vis;
    return vis > BVIS_MODULE_FUNCTION ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, n, "name");
    int scope = (n >= 0 && n < c->node_cap && c->nscope) ? c->nscope[n] : -1;
    if (!vn || scope < 0 || scope >= c->nscopes) return VO_STOP_0;
    const Scope *sc = &c->scopes[scope];
    for (int i = 0; i < sc->nparams; i++)
      if (sc->pnames[i] && sp_streq(sc->pnames[i], vn)) return VO_STOP_0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(scope, vn), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int nw = 0, ok = 1;
    /* Scan nodes of the scope directly so copied scopes not in c->lvws stay covered,
       and check c->nscope directly without touching IMEMO_DEP_SCOPE for unrelated scopes. */
    int lim = nt->count < c->node_cap ? nt->count : c->node_cap;
    for (int id = 0; id < lim && ok; id++) {
      if (id == n || c->nscope[id] != scope) continue;
      NodeKind wk = nt_kind(nt, id);
      if (wk == NK_LocalVariableReadNode) continue;
      const char *wn = nt_str(nt, id, "name");
      if (!wn || !sp_streq(wn, vn)) continue;
      if (nt_is_param_kind(wk)) { ok = 0; break; }
      if (!comp_is_local_write(wk)) continue;
      if (wk != NK_LocalVariableWriteNode) { ok = 0; break; }
      int val = nt_ref(nt, id, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) { ok = 0; break; }
      nw++;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, ok && nw > 0) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_CallNode) {
    int r = nt_ref(nt, n, "receiver");
    if ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || nt_ref(nt, n, "block") >= 0) return VO_STOP_0;
    const CallPlan p = cplan_user(c, n);
    if (p.mi < 0 || p.mi >= c->nscopes || c->scopes[p.mi].body < 0) return VO_STOP_0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_method(p.mi), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int ok = vo_walk_node(w, c->scopes[p.mi].body, depth + 1);
    /* (and every return of the method, a block's too) */
    if (ok) {
      NT_FOREACH_KIND(nt, NK_ReturnNode, rn) {
        if (!c->nscope || rn >= c->node_cap || c->nscope[rn] != p.mi) continue;
        int ra; const int *rv = nt_call_args(nt, rn, &ra);
        if (ra != 1 || !rv || rv[0] < 0 || !vo_walk_node(w, rv[0], depth + 1)) { ok = 0; break; }
      }
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, ok) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode ||
      k == NK_GlobalVariableWriteNode || k == NK_ClassVariableWriteNode ||
      k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode || k == NK_MultiWriteNode) {
    int val = nt_ref(nt, n, "value");
    return (val >= 0 && vo_walk_node(w, val, depth + 1)) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_ReturnNode ||
      k == NK_ParenthesesNode || k == NK_StatementsNode || k == NK_ElseNode ||
      k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode || k == NK_CaseMatchNode ||
      k == NK_BeginNode || k == NK_RescueModifierNode || k == NK_AndNode || k == NK_OrNode)
    return VO_CONT;
  return VO_STOP_0;
}

int dedit_vis_values(Compiler *c, int v) {
  if (v < 0 || v >= c->nt->count) return 0;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_FOLLOW_RETURN,
    .max_depth = 14,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = dedit_vis_node,
    .on_vp_special = vo_special_none
  };
  DeditVisWalk vw = { c, 0 };
  return vo_walk_run(c, &cfg, v, &vw) ? vw.words : 0;
}
/* See analyze.h. */
int dedit_vis_any(Compiler *c) {
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) if (dedit_edit_call(c, id) == DEDIT_VIS) return 1;
  return 0;
}
int dedit_undef_any(Compiler *c) {
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    int kind = dedit_edit_call(c, id);
    if (kind == DEDIT_UNDEF || kind == DEDIT_REMOVE) return 1;
  }
  return 0;
}
int dedit_edit_used(Compiler *c) {
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) if (dedit_edit_call(c, id)) return 1;
  return 0;
}

/* Is module `mod` included or prepended by class/module `k`, directly or
   through another mixed-in module? Consults the load record as well as
   analysis's included_mods / prepended_mods.
   Returns 1 (definitely), -1 (conditionally / may not run), or 0 (no). */
static int tmc_includes(const Compiler *c, int k, int mod) {
  if (k < 0 || k >= c->nclasses || mod < 0 || mod >= c->nclasses) return 0;
  unsigned char sbuf[256];
  int wbuf[512];
  unsigned char wsbuf[512];
  int nc = c->nclasses;
  unsigned char *seen = nc <= 256 ? (memset(sbuf, 0, (size_t)nc), sbuf) : sp_xcalloc((size_t)nc, 1);
  int *work = nc <= 256 ? wbuf : sp_xmalloc(sizeof(int) * (size_t)(2 * nc));
  unsigned char *wsure = nc <= 256 ? wsbuf : sp_xmalloc(sizeof(unsigned char) * (size_t)(2 * nc));
  int top = 0, uncertain = 0, definite = 0;
  seen[k] = 2;
  work[top] = k; wsure[top++] = 1;
  while (top > 0 && !definite) {
    int cur = work[--top];
    int csure = wsure[top];
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins((Compiler *)c, cur, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
      int x = elab_mixin_module((Compiler *)c, &mx[i]);
      int nsure = csure && mx[i].applied && !mx[i].cond && !mx[i].may && !mx[i].unplaced;
      /* (a builtin class's reopening that may not run: the class is there either way) */
      if (nsure && c->classes[cur].name && is_builtin_reopen_name(c->classes[cur].name) && elab_point_may((Compiler *)c, mx[i].node))
        nsure = 0;
      /* (Object's include that a question may run ahead of: its ancestry cell tells) */
      if (nsure && cur == comp_core_class((Compiler *)c, CORE_OBJECT) && mx[i].node >= 0 && nt_int(c->nt, mx[i].node, "mixin_anc_cell", 0))
        nsure = 0;
      if (x == mod) {
        if (nsure) { definite = 1; break; }
        uncertain = 1;
      } else if (x >= 0 && x < nc) {
        unsigned char need = nsure ? 2 : 1;
        if (seen[x] < need) { seen[x] = need; work[top] = x; wsure[top++] = (unsigned char)nsure; }
      }
    }
    if (definite) break;
    const ClassInfo *ci = &c->classes[cur];
    for (int m = 0; m < ci->nincluded_mods; m++) {
      int x = ci->included_mods[m];
      int in_rec = 0;
      for (int i = 0; i < nmx; i++)
        if (mx[i].kind == LR_INCLUDE && elab_mixin_module((Compiler *)c, &mx[i]) == x) { in_rec = 1; break; }
      if (in_rec) continue;
      if (x == mod) {
        if (csure) { definite = 1; break; }
        uncertain = 1;
      } else if (x >= 0 && x < nc) {
        unsigned char need = csure ? 2 : 1;
        if (seen[x] < need) { seen[x] = need; work[top] = x; wsure[top++] = (unsigned char)csure; }
      }
    }
    if (definite) break;
    for (int m = 0; m < ci->nprepended_mods; m++) {
      int x = ci->prepended_mods[m];
      int in_rec = 0;
      for (int i = 0; i < nmx; i++)
        if (mx[i].kind == LR_PREPEND && elab_mixin_module((Compiler *)c, &mx[i]) == x) { in_rec = 1; break; }
      if (in_rec) continue;
      if (x == mod) {
        if (csure) { definite = 1; break; }
        uncertain = 1;
      } else if (x >= 0 && x < nc) {
        unsigned char need = csure ? 2 : 1;
        if (seen[x] < need) { seen[x] = need; work[top] = x; wsure[top++] = (unsigned char)csure; }
      }
    }
  }
  if (seen != sbuf) free(seen);
  if (work != wbuf) free(work);
  if (wsure != wsbuf) free(wsure);
  return definite ? 1 : (uncertain ? -1 : 0);
}
/* Is program module `mod` among the ancestors of the builtin class `self_cls`
   by way of a program reopening of it or of a builtin ancestor (`class Hash;
   include DeepMergeable; end`, `class Numeric; include M; end`, `module
   Enumerable; include M; end`)? Returns 1 (definitely), -1 (maybe), 0 (no). */
static int tmc_prog_module_in_builtin(Compiler *c, const char *self_cls, int mod) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  const char *chain[8]; int n = 0;
  chain[n++] = self_cls;
  if (sp_streq(self_cls, "Integer") || sp_streq(self_cls, "Float") ||
      sp_streq(self_cls, "Complex") || sp_streq(self_cls, "Rational")) chain[n++] = "Numeric";
  if (sp_streq(self_cls, "Process::Tms")) chain[n++] = "Struct";
  if (sp_streq(self_cls, "Array") || sp_streq(self_cls, "Hash") || sp_streq(self_cls, "Range") ||
      sp_streq(self_cls, "Enumerator") || sp_streq(self_cls, "Process::Tms") || sp_streq(self_cls, "Dir") ||
      sp_streq(self_cls, "ARGF.class") || sp_streq(self_cls, "IO")) chain[n++] = "Enumerable";
  if (sp_streq(self_cls, "String") || sp_streq(self_cls, "Symbol") || sp_streq(self_cls, "Time") ||
      (n > 1 && sp_streq(chain[1], "Numeric"))) chain[n++] = "Comparable";
  chain[n++] = "Object";
  chain[n++] = "Kernel";
  int uncertain = 0;
  for (int i = 0; i < n; i++) {
    int k = comp_builtin_class_named(c, chain[i]);
    if (k < 0) continue;
    int r = tmc_includes(c, k, mod);
    if (r == 1) return 1;
    if (r < 0) uncertain = 1;
  }
  return uncertain ? -1 : 0;
}
/* Does class k mix in program module mod only through its prepends (the record's, or analysis's where the record
   does not hold the mixin)? 1 also where the record may not have run the mixin. */
static int class_prepends_module(Compiler *c, int k, int mod) {
  int nmx = 0;
  const LrMixin *mx = elab_class_mixins(c, k, &nmx);
  for (int i = 0; i < nmx; i++) {
    if (mx[i].kind != LR_PREPEND) continue;
    int x = elab_mixin_module(c, &mx[i]);
    if (x < 0 || x >= c->nclasses || x == mod || tmc_includes(c, x, mod) != 0) return 1;
  }
  const ClassInfo *ci = &c->classes[k];
  for (int i = 0; i < ci->nprepended_mods; i++) {
    int x = ci->prepended_mods[i];
    if (x < 0 || x >= c->nclasses || x == mod || tmc_includes(c, x, mod) != 0) return 1;
  }
  return 0;
}
/* Is class entry `cid` the program's reopening of a builtin module
   (`module Comparable; def m; end`)? A builtin value (an Integer, a
   String, an Array) carries no program class id, so an is_a? or a `when`
   on that entry must also ask the runtime, which knows the builtin
   classes that include the module. A program's own module of the same
   leaf name in another module (`Ns::Comparable`) is not one. */
int class_is_builtin_module_reopen(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses || !comp_class_is_module(c, &c->classes[cid])) return 0;
  const char *qn = class_ruby_name(c, cid);
  return qn && is_builtin_module_name(qn) && builtin_class_id(qn) != 0;
}
/* Is class entry `cid` the program's reopening of a builtin class
   (`class Module; def m; end`, Method, BasicObject, Data)? Its values
   (String, a Method, 5) carry the builtin's own tag or id, never the
   entry's, so an is_a?, an instance_of? or a `when` on that entry must also
   ask the runtime, by the class's Ruby name (Process::Status, not Status),
   as for a builtin module (class_is_builtin_module_reopen). A program's own
   class of the same leaf name in another module (`Ns::Method`) is not one,
   and neither is a constant the program assigns (`Data = Struct.new(:a)`,
   `BasicObject = Class.new`): only a `class` header reopens. */
int class_is_builtin_class_reopen(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  int def = c->classes[cid].def_node;
  if (def >= 0 && nt_kind(c->nt, def) != NK_ClassNode) return 0;
  if (def < 0 && (comp_class_in_namespace(c, cid) || c->classes[cid].is_singleton_of ||
                  comp_class_is_module(c, &c->classes[cid]))) return 0;
  const char *qn = class_ruby_name(c, cid);
  return qn && is_builtin_class_name(qn);
}
/* See codegen_internal.h. */
int module_on_class_object_path(Compiler *c, int mod, int object_own, int module_recv) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  int maybe = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *n = c->classes[k].name;
    /* (Class's reopening is a module of its own, CLASS_REOPEN_NAME) */
    int creo = k == comp_core_class(c, CORE_CLASS_REOPEN);
    if (!n || (!creo && builtin_class_id(n) == 0 && !class_is_builtin_class_reopen(c, k))) continue;
    int inc = tmc_includes(c, k, mod);
    if (inc == 0) continue;
    int slot = creo ? CORE_CLASS_REOPEN : c->classes[k].core_slot;
    /* (a builtin no class object descends from, String or Array, is off the path) */
    int on = 0;
    if (slot == CORE_OBJECT) on = !object_own || class_prepends_module(c, k, mod);
    else if (slot == CORE_KERNEL || slot == CORE_BASIC_OBJECT) on = !object_own;
    /* (a module is no instance of Class) */
    else if ((slot == CORE_CLASS || slot == CORE_CLASS_REOPEN) && module_recv) continue;
    else on = slot < 0 || slot == CORE_CLASS || slot == CORE_MODULE || slot == CORE_CLASS_REOPEN;
    /* (a mixin into Class under a condition, `class Class; include Q if ...; end`, may not run: 2, unless another
       one places it. Under a condition into Object, Kernel or Module it counts as run, as before) */
    if (on && (inc > 0 || (slot != CORE_CLASS && slot != CORE_CLASS_REOPEN))) return 1;
    if (on) maybe = 1;
  }
  return maybe ? 2 : 0;
}
/* Is program module `mod` mixed into some builtin class (or builtin
   module) by a reopening of it, directly or through another module? */
int builtin_reopen_includes_module(Compiler *c, int mod) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *n = c->classes[k].name;
    if (!n || (builtin_class_id(n) == 0 && !class_is_builtin_class_reopen(c, k))) continue;
    if (tmc_includes(c, k, mod) != 0) return 1;
  }
  return 0;
}
/* Can a class of a host (--ext-class) under the builtin class of t answer otherwise than that class? Its objects have
   the type t: instance_of? the builtin class, and a module that the class can include or a class of the program that it
   can be under, are asked of the value. */
static int ext_sub_answers_own(Compiler *c, TyKind t, const char *cn, int mod, int exact) {
  static const char *const mixed[] = { "Enumerable", "Kernel", NULL };
  const char *base = ty_is_array(t) ? "Array" : ty_is_hash(t) ? "Hash" : ty_is_string(t) ? "String" : t == TY_TIME ? "Time" : NULL;
  if (!g_ext_classes || !*g_ext_classes || !base || !cn) return 0;
  if (mod >= 0 && !class_is_builtin_or_standin(c, mod)) return comp_class_is_module(c, &c->classes[mod]) || class_builtin_parent(c, mod) != 0;
  if (exact) return sp_streq(cn, base);
  if (t == TY_STRING || t == TY_TIME) return is_builtin_module_name(cn) && !sp_streq(cn, "Comparable") && !sp_streq(cn, "Kernel");
  return is_builtin_module_name(cn) && !str_in(cn, mixed);
}
int ty_matches_class(Compiler *c, TyKind t, const char *cn, int mod, int exact) {
  return ext_sub_answers_own(c, t, cn, mod, exact) ? -1 : ty_matches_class_plain(c, t, cn, mod, exact);
}
/* ...of a value that is no object of a host's class (a copy of one, an Array just made) */
int ty_matches_class_plain(Compiler *c, TyKind t, const char *cn, int mod, int exact) {
  if (t == TY_METHOD) {
    if (mod >= 0 && mod < c->nclasses &&
        !class_is_builtin_class_reopen(c, mod) && !class_is_builtin_module_reopen(c, mod)) {
      if (exact) return 0;
      int m1 = tmc_prog_module_in_builtin(c, "Method", mod);
      int m2 = tmc_prog_module_in_builtin(c, "UnboundMethod", mod);
      return m1 == m2 ? m1 : -1;
    }
    if (cn && (sp_streq(cn, "Method") || sp_streq(cn, "UnboundMethod"))) return -1;
    if (exact) return 0;
    if (is_object_root(cn)) return 1;
    int m1 = tmc_prog_module_in_builtin(c, "Method", mod);
    int m2 = tmc_prog_module_in_builtin(c, "UnboundMethod", mod);
    return m1 == m2 ? m1 : -1;
  }
  const char *self_cls = NULL;
  switch (t) {
  case TY_STRING: self_cls = "String"; break;
  case TY_INT: case TY_BIGINT: self_cls = "Integer"; break;
  case TY_FLOAT: self_cls = "Float"; break;
  case TY_SYMBOL: self_cls = "Symbol"; break;
  case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_TIME_RANGE: case TY_OBJ_RANGE: self_cls = "Range"; break;
  case TY_NIL: self_cls = "NilClass"; break;
  case TY_BOOL: self_cls = "Boolean"; break; /* true/false split handled at call site */
  case TY_FIBER: self_cls = "Fiber"; break;
  case TY_THREAD: self_cls = "Thread"; break;
  case TY_QUEUE: self_cls = "Queue"; break;
  case TY_MUTEX: self_cls = "Mutex"; break;
  case TY_CONDVAR: self_cls = "ConditionVariable"; break;
  case TY_ENUMERATOR: self_cls = "Enumerator"; break;
  case TY_TIME: self_cls = "Time"; break;
  case TY_COMPLEX: self_cls = "Complex"; break;
  case TY_RATIONAL: self_cls = "Rational"; break;
  case TY_REGEX: self_cls = "Regexp"; break;
  case TY_MATCHDATA: self_cls = "MatchData"; break;
  case TY_PROC: self_cls = "Proc"; break;
  case TY_RANDOM: self_cls = "Random"; break;
  case TY_IO: self_cls = "IO"; break;
  case TY_OPENSTRUCT: self_cls = "OpenStruct"; break;
  case TY_DIR: self_cls = "Dir"; break;
  case TY_CURRY: self_cls = "Proc"; break;
  case TY_PROCESS_STATUS: self_cls = "Process::Status"; break;
  case TY_TMS: self_cls = "Process::Tms"; break;
  case TY_ADDRINFO: self_cls = "Addrinfo"; break;
  case TY_SOCKOPT: self_cls = "Socket::Option"; break;
  case TY_ARGF: self_cls = "ARGF.class"; break;   /* (as ARGF.class names it) */
  default: break;
  }
  if (ty_is_array(t)) self_cls = "Array";
  else if (ty_is_hash(t)) self_cls = "Hash";
  if (!self_cls) return -1;
  /* A program class/module that is not a top-level reopened builtin (e.g.
     `Box::String`, `N::Integer`, `BasicObject = Class.new`) must not match
     builtin scalar types by leaf name; only a program module actually mixed
     into `self_cls` can match. */
  if (mod >= 0 && mod < c->nclasses &&
      !class_is_builtin_class_reopen(c, mod) && !class_is_builtin_module_reopen(c, mod))
    return exact ? 0 : tmc_prog_module_in_builtin(c, self_cls, mod);
  if (cn && !strncmp(cn, "Thread::", 8) && is_thread_class_name(cn + 8)) cn += 8;
  /* one type, two classes told apart by the object: a Monitor is a Mutex
     with its reentrant flag on, a SizedQueue a Queue with a bound */
  if (t == TY_MUTEX && sp_feature_enabled("monitor") && (sp_streq(cn, "Mutex") || sp_streq(cn, "Monitor"))) return -1;
  if (t == TY_QUEUE && (sp_streq(cn, "SizedQueue") || (exact && sp_streq(cn, "Queue")))) return -1;
  if (sp_streq(cn, self_cls)) return 1;
  if (exact) return 0;
  if (is_object_root(cn)) return 1;
  if (sp_streq(cn, "Comparable") && (t == TY_STRING || t == TY_INT || t == TY_BIGINT ||
                                     t == TY_FLOAT || t == TY_SYMBOL || t == TY_TIME ||
                                     t == TY_COMPLEX || t == TY_RATIONAL)) return 1;
  if (sp_streq(cn, "Numeric") && (ty_is_numeric(t) ||
                                  t == TY_COMPLEX || t == TY_RATIONAL)) return 1;
  if (sp_streq(cn, "Enumerable") && (ty_is_array(t) || ty_is_hash(t) || t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE ||
                                     t == TY_TIME_RANGE || t == TY_OBJ_RANGE ||
                                     t == TY_ENUMERATOR || t == TY_DIR || t == TY_TMS || t == TY_ARGF)) return 1;
  if (sp_streq(cn, "Struct") && t == TY_TMS) return 1;
  /* a program module the program mixed into this builtin by reopening it */
  int bm = tmc_prog_module_in_builtin(c, self_cls, mod);
  if (bm != 0) return bm;
  return 0;
}

int cg_scope_unemitted(Compiler *c, int id) {
  int si = id >= 0 && id < c->node_cap ? c->nscope[id] : 0;
  const Scope *sc = si > 0 && si < c->nscopes ? &c->scopes[si] : NULL;
  return sc && sc->def_node >= 0 && sc->name && !scope_written(c, &c->scopes[si]);
}

static int cp_is_const_reflect_name(const char *nm) {
  return nm && (is_const_query_name(nm) || is_constants_list_name(nm) ||
                is_const_set_name(nm) || is_remove_const_name(nm) ||
                is_autoload_query_name(nm) || is_code_eval_name(nm) || is_local_reflection(nm));
}

/* Does constant read/path `id` name `GC` in a position that may observe heap
   allocation counts (e.g. GC.stat, GC.stat_heap, GC.send, or escaping GC as a
   value)? Pure control calls like GC.start / GC.disable do not read counts. */
static int cp_gc_may_observe_allocs(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  const char *kn = key_name(c, id), *nn = nt_str(nt, id, "name");
  if (!((kn && sp_streq(kn, "GC")) || (nn && sp_streq(nn, "GC")))) return 0;
  int p = par && id >= 0 && id < nt->count ? par[id] : -1;
  if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id) {
    const char *cn = nt_str(nt, p, "name");
    if (cn && (sp_streq(cn, "start") || sp_streq(cn, "enable") || sp_streq(cn, "disable") ||
               sp_streq(cn, "compact") || sp_streq(cn, "stress") || sp_streq(cn, "stress=") ||
               sp_streq(cn, "auto_compact") || sp_streq(cn, "auto_compact=")))
      return 0;
  }
  return 1;
}

/* Any emitted reflection, dynamic eval/send, ObjectSpace, GC.stat, const_added
   hook, or C extension can observe constants or allocated literals dynamically. */
int cg_program_has_const_reflection(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (c->n_cext_extensions > 0) return 1;
  if (an_user_method_kinds(c, "const_added")) return 1;
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    const char *dn = nt_str(nt, id, "name");
    if (dn && is_const_added_name(dn)) return 1;
  }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_NONE || cg_scope_unemitted(c, id)) continue;
    if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
      if (is_object_space_name(key_name(c, id)) || is_object_space_name(nt_str(nt, id, "name")) ||
          cp_gc_may_observe_allocs(c, par, id))
        return 1;
    }
    else if (k == NK_SuperNode || k == NK_ForwardingSuperNode) {
      int si = id < c->node_cap ? c->nscope[id] : 0;
      const char *sn = si > 0 && si < c->nscopes ? c->scopes[si].name : NULL;
      if (cp_is_const_reflect_name(sn)) return 1;
    }
    else if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      if (is_const_query_name(nm) || is_constants_list_name(nm) ||
          is_const_set_name(nm) || is_remove_const_name(nm) ||
          is_autoload_query_name(nm) || is_local_reflection(nm))
        return 1;
      if (is_class_eval_text_name(nm) || is_instance_eval_family(nm)) {
        int ac = 0;
        call_args(nt, id, &ac);
        if (nt_ref(nt, id, "block") < 0 || ac > 0) return 1;
      }
      else if (is_code_eval_name(nm)) return 1;
      if (is_send_family(nm)) {
        const char *sn = call_sent_name(nt, id, NULL);
        if (!sn || cp_is_const_reflect_name(sn)) return 1;
      }
      if (is_method_object_maker(nm)) {
        int ac = 0;
        const int *av = call_args(nt, id, &ac);
        if (ac >= 1 && av && av[0] >= 0) {
          NodeKind ak = nt_kind(nt, av[0]);
          const char *an = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                           ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
          if (!an || cp_is_const_reflect_name(an)) return 1;
        }
      }
    }
  }
  return 0;
}

static int cp_builtin_method_unmodified(Compiler *c, int site, const char *cls, const char *nm) {
  return cls && nm && cplan_builtin_reopen_def(c, site, cls, nm, NULL) == -1;
}

static const char *cp_builtin_class_of_ty(TyKind t) {
  switch (t) {
    case TY_INT: return "Integer";
    case TY_FLOAT: return "Float";
    case TY_STRING: return "String";
    case TY_SYMBOL: return "Symbol";
    case TY_BOOL: return NULL;
    case TY_NIL: return "NilClass";
    case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_OBJ_RANGE: return "Range";
    case TY_REGEX: return "Regexp";
    case TY_RATIONAL: return "Rational";
    case TY_COMPLEX: return "Complex";
    default:
      if (ty_is_array(t) || ty_is_obj_array(t)) return "Array";
      if (ty_is_hash(t)) return "Hash";
      return NULL;
  }
}

static const char *cp_builtin_class_of_node(Compiler *c, int id) {
  if (id < 0) return NULL;
  switch (nt_kind(c->nt, id)) {
    case NK_IntegerNode: return "Integer";
    case NK_FloatNode: return "Float";
    case NK_StringNode: return "String";
    case NK_SymbolNode: return "Symbol";
    case NK_TrueNode: return "TrueClass";
    case NK_FalseNode: return "FalseClass";
    case NK_NilNode: return "NilClass";
    case NK_RationalNode: return "Rational";
    case NK_ImaginaryNode: return "Complex";
    case NK_RegularExpressionNode: return "Regexp";
    case NK_ArrayNode: return "Array";
    case NK_HashNode: return "Hash";
    case NK_RangeNode: return "Range";
    default:
      return cp_builtin_class_of_ty(repr_as_ty(c, id));
  }
}

/* Is p a static, already-defined class/module path with no
   pending presence flag (so reading p cannot raise or load anything)? */
static int cp_static_class_path_pure(Compiler *c, int p, int depth) {
  const NodeTable *nt = c->nt;
  if (depth > 32) return 0;
  if (p < 0) return 1;
  NodeKind k = nt_kind(nt, p);
  if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return 0;
  if (k == NK_ConstantPathNode && !cp_static_class_path_pure(c, nt_ref(nt, p, "parent"), depth + 1))
    return 0;
  int ci = const_node_class_index(c, p);
  if (ci >= 0) {
    if (an_class_needs_presence(c, ci) || an_class_presence_is_read(c, ci)) return 0;
    if (c->classes[ci].is_builtin_const) return 1;
    int def = c->classes[ci].def_node;
    return def >= 0 && elab_cmp(elab_point_of(c, def), elab_point_from(c, p)) == PROG_BEFORE;
  }
  if (k == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, p, "name");
    return nm && (is_builtin_class_name(nm) || is_builtin_module_name(nm));
  }
  return 0;
}

int cg_static_class_path_pure(Compiler *c, int p) {
  return cp_static_class_path_pure(c, p, 0);
}

static int cp_is_wellknown_float_or_math_const(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode) return 0;
  if (holder_const_slot(c, id, const_key_at(c, id), NULL)) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0 || nt_kind(nt, par) != NK_ConstantReadNode) return 0;
  int pci = const_node_class_index(c, par);
  if (pci >= 0 && !(c->classes[pci].enclosing_class < 0 &&
                    (c->classes[pci].is_builtin_const || is_builtin_reopen(c->classes[pci].name))))
    return 0;
  return is_pure_numeric_const(nt_str(nt, par, "name"), nt_str(nt, id, "name"));
}

static int cp_expr_is_pure(Compiler *c, int id, int depth);
int cg_expr_is_pure(Compiler *c, int id) { return cp_expr_is_pure(c, id, 0); }

static int cp_hash_key_pure(Compiler *c, int id, int site, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 64) return 0;
  const char *cls = NULL;
  switch (nt_kind(nt, id)) {
    case NK_StringNode: cls = "String"; break;
    case NK_SymbolNode: cls = "Symbol"; break;
    case NK_IntegerNode: cls = "Integer"; break;
    case NK_FloatNode: cls = "Float"; break;
    case NK_TrueNode: cls = "TrueClass"; break;
    case NK_FalseNode: cls = "FalseClass"; break;
    case NK_NilNode: cls = "NilClass"; break;
    case NK_RegularExpressionNode:
      if (!cp_expr_is_pure(c, id, depth + 1)) return 0;
      cls = "Regexp";
      break;
    case NK_ConstantReadNode:
    case NK_ConstantPathNode: {
      if (!cp_expr_is_pure(c, id, depth + 1)) return 0;
      TyKind t = repr_as_ty(c, id);
      if (t == TY_BOOL)
        return cp_builtin_method_unmodified(c, site, "TrueClass", "hash") &&
               cp_builtin_method_unmodified(c, site, "TrueClass", "eql?") &&
               cp_builtin_method_unmodified(c, site, "FalseClass", "hash") &&
               cp_builtin_method_unmodified(c, site, "FalseClass", "eql?");
      cls = (t == TY_STRING || t == TY_SYMBOL || t == TY_INT || t == TY_FLOAT || t == TY_NIL || t == TY_REGEX)
            ? cp_builtin_class_of_ty(t) : NULL;
      break;
    }
    default:
      return 0;
  }
  return cls && cp_builtin_method_unmodified(c, site, cls, "hash") &&
         cp_builtin_method_unmodified(c, site, cls, "eql?");
}

/* Calling `.freeze` on `id` is pure (cannot mutate shared state) only when
   `id` evaluates to an immutable value, or `id` constructs a fresh unshared
   object (literal array, hash, string, range, regexp, unary + on string
   literal, or nested freeze of a fresh receiver). */
static int cp_expr_is_fresh_for_freeze(Compiler *c, int id, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 64) return 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode:
    case NK_FloatNode:
    case NK_TrueNode:
    case NK_FalseNode:
    case NK_NilNode:
    case NK_SymbolNode:
    case NK_RationalNode:
    case NK_ImaginaryNode:
    case NK_StringNode:
    case NK_RegularExpressionNode:
    case NK_ArrayNode:
    case NK_HashNode:
    case NK_RangeNode:
      return 1;
    case NK_ParenthesesNode: {
      int body = nt_ref(nt, id, "body");
      if (body < 0) return 1;
      if (nt_kind(nt, body) != NK_StatementsNode)
        return cp_expr_is_fresh_for_freeze(c, body, depth + 1);
      int n = 0; const int *st = nt_arr(nt, body, "body", &n);
      return n <= 0 ? 1 : cp_expr_is_fresh_for_freeze(c, st[n - 1], depth + 1);
    }
    case NK_CallNode: {
      const char *nm = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      if (!nm || recv < 0) return 0;
      if (is_freeze_name(nm)) return cp_expr_is_fresh_for_freeze(c, recv, depth + 1);
      if (is_unary_sign(nm) || is_add_sub_mul(nm)) return 1;
      return 0;
    }
    default: {
      TyKind t = repr_as_ty(c, id);
      return t == TY_INT || t == TY_FLOAT || t == TY_SYMBOL || t == TY_BOOL ||
             t == TY_NIL || t == TY_RATIONAL || t == TY_COMPLEX;
    }
  }
}

/* Strictly sound purity predicate for constant initializers: returns 1 only
   when evaluating `id` cannot raise, cannot run user code, cannot mutate
   external state, and cannot trigger an autoload. */
static int cp_expr_is_pure(Compiler *c, int id, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 64) return 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode:
    case NK_FloatNode:
    case NK_TrueNode:
    case NK_FalseNode:
    case NK_NilNode:
    case NK_StringNode:
    case NK_SymbolNode:
    case NK_RationalNode:
    case NK_ImaginaryNode:
      return 1;
    case NK_RegularExpressionNode: {
      const char *src = nt_str(nt, id, "unescaped");
      if (!src) return 0;
      int flg = nt_regexp_engine_flags(nt_regexp_opts(nt, id));
      return sp_re_literal_error(src, (int)strlen(src), flg) == NULL;
    }
    case NK_ParenthesesNode: {
      int body = nt_ref(nt, id, "body");
      if (body < 0) return 1;
      if (nt_kind(nt, body) != NK_StatementsNode) return cp_expr_is_pure(c, body, depth + 1);
      int n = 0; const int *st = nt_arr(nt, body, "body", &n);
      for (int i = 0; i < n; i++) if (!cp_expr_is_pure(c, st[i], depth + 1)) return 0;
      return 1;
    }
    case NK_ArrayNode: {
      int n = 0; const int *els = nt_arr(nt, id, "elements", &n);
      for (int i = 0; i < n; i++) {
        if (els[i] < 0 || nt_kind(nt, els[i]) == NK_SplatNode) return 0;
        if (!cp_expr_is_pure(c, els[i], depth + 1)) return 0;
      }
      return 1;
    }
    case NK_HashNode: {
      int n = 0; const int *els = nt_arr(nt, id, "elements", &n);
      for (int i = 0; i < n; i++) {
        if (els[i] < 0 || nt_kind(nt, els[i]) != NK_AssocNode) return 0;
        if (!cp_hash_key_pure(c, nt_ref(nt, els[i], "key"), els[i], depth + 1)) return 0;
        if (!cp_expr_is_pure(c, nt_ref(nt, els[i], "value"), depth + 1)) return 0;
      }
      return 1;
    }
    case NK_RangeNode: {
      int l = nt_ref(nt, id, "left"), r = nt_ref(nt, id, "right");
      if (l >= 0 && !cp_expr_is_pure(c, l, depth + 1)) return 0;
      if (r >= 0 && !cp_expr_is_pure(c, r, depth + 1)) return 0;
      if (l >= 0 && r >= 0) {
        NodeKind lk = nt_kind(nt, l), rk = nt_kind(nt, r);
        if (lk != rk) return 0;
        const char *cls = lk == NK_IntegerNode ? "Integer" :
                          lk == NK_FloatNode   ? "Float" :
                          lk == NK_StringNode  ? "String" : NULL;
        if (!cls || !cp_builtin_method_unmodified(c, id, cls, "<=>")) return 0;
      }
      return 1;
    }
    case NK_ConstantReadNode:
    case NK_ConstantPathNode: {
      if (cp_is_wellknown_float_or_math_const(c, id)) return 1;
      if (nt_kind(nt, id) == NK_ConstantPathNode) {
        int par = nt_ref(nt, id, "parent");
        if (par >= 0 && !cp_static_class_path_pure(c, par, 0)) return 0;
        if (par >= 0 && const_path_on_class_value(c, id, repr_as_ty(c, par))) return 0;
      }
      HolderRef h;
      if (holder_of_node_slot(c, id, &h) && h.kind == HK_CONST && h.lv) {
        LocalVar *lv = h.lv;
        return !const_has_flag(lv) && lv->type != TY_UNKNOWN && lv->type != TY_VOID &&
               !lv->init_guarded && an_const_read_finds(c, id, lv->name);
      }
      return cp_static_class_path_pure(c, id, 0);
    }
    case NK_CallNode: {
      if (nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 0;
      int recv = nt_ref(nt, id, "receiver");
      const char *nm = nt_str(nt, id, "name");
      if (recv < 0 || !nm) return 0;
      int argc = 0; const int *argv = call_args(nt, id, &argc);
      if (argc == 0 && is_freeze_name(nm)) {
        if (!cp_expr_is_pure(c, recv, depth + 1)) return 0;
        if (!cp_expr_is_fresh_for_freeze(c, recv, depth + 1)) return 0;
        const char *rcls = cp_builtin_class_of_node(c, recv);
        if (!rcls) {
          if (repr_as_ty(c, recv) == TY_BOOL)
            return cplan_builtin_call(c, id) ||
                   (cp_builtin_method_unmodified(c, id, "TrueClass", "freeze") &&
                    cp_builtin_method_unmodified(c, id, "FalseClass", "freeze"));
          return 0;
        }
        return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, rcls, "freeze");
      }
      if (argc == 0 && is_unary_sign(nm)) {
        if (!cp_expr_is_pure(c, recv, depth + 1)) return 0;
        TyKind rt = repr_as_ty(c, recv);
        if (rt == TY_FLOAT)
          return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Float", nm);
        if (rt == TY_INT) {
          int ok = !is_unary_minus(nm) || g_wrap_mode || (g_promote_mode && !g_no_bigint);
          if (!ok && nt_kind(nt, recv) == NK_IntegerNode && !nt_str(nt, recv, "bigval")) {
            int64_t v = nt_int(nt, recv, "value", 0);
            int64_t lo = sp_target_int_bits == 32 ? (int64_t)INT32_MIN : INT64_MIN;
            ok = v > lo;
          }
          if (ok) return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Integer", nm);
        }
        if (!is_unary_minus(nm) && nt_kind(nt, recv) == NK_StringNode)
          return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "String", "+@");
        return 0;
      }
      if (argc == 1 && argv && is_add_sub_mul(nm)) {
        int a0 = argv[0];
        if (a0 < 0) return 0;
        if (nt_kind(nt, recv) == NK_IntegerNode && nt_kind(nt, a0) == NK_IntegerNode &&
            !nt_str(nt, recv, "bigval") && !nt_str(nt, a0, "bigval")) {
          int64_t lv = nt_int(nt, recv, "value", 0);
          int64_t rv = nt_int(nt, a0, "value", 0);
          if (lv >= -1000000000LL && lv <= 1000000000LL && rv >= -1000000000LL && rv <= 1000000000LL) {
            int64_t res = nm[0] == '+' ? lv + rv : nm[0] == '-' ? lv - rv : lv * rv;
            int64_t lo = sp_target_int_bits == 32 ? (int64_t)INT32_MIN : INT64_MIN;
            int64_t hi = sp_target_int_bits == 32 ? (int64_t)INT32_MAX : INT64_MAX;
            if (res >= lo && res <= hi)
              return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Integer", nm);
          }
        }
        if (nt_kind(nt, recv) == NK_FloatNode && nt_kind(nt, a0) == NK_FloatNode)
          return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Float", nm);
      }
      return 0;
    }
    default:
      return 0;
  }
}

/* The value ENV.delete(k)'s literal block answers when k is unset: its
   last statement (codegen_internal.h; repr_call_returns_handle asks it) */
int env_delete_block_value(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  int recv = is_delete_name(nm) ? nt_ref(nt, v, "receiver") : -1;
  int blk = recv >= 0 ? nt_ref(nt, v, "block") : -1, argc = 0;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !env_value_recv(c, recv, repr_as_ty(c, recv)))
    return -1;
  call_args(nt, v, &argc);
  if (argc != 1) return -1;
  int body = nt_ref(nt, blk, "body"), n = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  return n > 0 ? bb[n - 1] : -1;
}

/* See analyze_internal.h. */
void an_replace_child(Compiler *c, int parent, int old, int with) {
  NodeTable *nt = (NodeTable *)c->nt;
  nt_replace_child(nt, parent, old, with);
  NodeKind pk = nt_kind(nt, parent);
  if (pk != NK_OptionalParameterNode && pk != NK_OptionalKeywordParameterNode) return;
  for (int si = 0; si < c->nscopes; si++) {
    Scope *ds = &c->scopes[si];
    for (int q = 0; ds->pdefault && q < ds->nparams; q++)
      if (ds->pdefault[q] == old) ds->pdefault[q] = with;
  }
}

void arg_layout_free(ArgLayout *L) {
  if (L->from != L->from_inline) free(L->from);
  if (L->arg != L->arg_inline) free(L->arg);
  L->from = NULL; L->arg = NULL;
}

/* Returns 1 if `right` is a `Float::INFINITY` / `nil` / absent range endpoint. */
int lazy_endpoint_is_infinite(Compiler *c, int right) {
  const NodeTable *nt = c->nt;
  if (right < 0) return 1;
  NodeKind rk = nt_kind(nt, right);
  if (rk == NK_NilNode) return 1;
  if (rk == NK_ConstantPathNode) {
    const char *cpnm = nt_str(nt, right, "name");
    if (cpnm && sp_streq(cpnm, "INFINITY")) {
      int par = nt_ref(nt, right, "parent");
      const char *parnm = (par >= 0 &&
                           nt_kind(nt, par) == NK_ConstantReadNode)
                          ? nt_str(nt, par, "name") : NULL;
      if (parnm && sp_streq(parnm, "Float")) return 1;
    }
  }
  return 0;
}

/* SPINEL_DSEND at compile time: `table` takes the table for a program of any size, `switch` never. */
int dsend_env_mode(void) {
  static int m = -1;
  if (m < 0) { const char *e = getenv("SPINEL_DSEND"); m = !e ? 0 : sp_streq(e, "table") ? 1 : sp_streq(e, "switch") ? 2 : 0; }
  return m;
}

/* Does a builtin answer the name, on some value or on some class value? */
int dsend_builtin_name(Compiler *c, const char *n) {
  int lo = 0, hi = -1;
  if (core_method_name_any(n) || core_class_value_name_any(n) || builtin_every_object_answers(n, 1) ||
      builtin_name_arity_span(n, 0, &lo, &hi) || builtin_name_arity_span(n, 1, &lo, &hi) || is_send_family(n))
    return 1;
  for (int i = 0; kernel_private_method_at(i); i++) if (sp_streq(kernel_private_method_at(i), n)) return 1;
  for (int i = 0; i < c->n_native_methods; i++) if (sp_streq(c->native_methods[i].name, n)) return 1;
  return 0;
}

/* Can `initialize` (scope initm) take this call: the positional count within
   its required..required+optional range (or any, with a rest), every literal
   keyword one it names (or a **rest), and every required keyword supplied
   (or a **splat that might supply it)? Read off the def's own parameter
   lists, which say which of pnames are keywords. A `*splat` has a run-time
   length: the positionals beside it only bound the count from above, and the
   layout checks the rest when the call runs. */
int init_accepts_kw_call(Compiler *c, int initm, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  Scope *sc = &c->scopes[initm];
  ScopeParams sp = repr_scope_params(c, initm);
  int pn = sc->def_node >= 0 ? nt_ref(nt, sc->def_node, "parameters") : -1;
  int nreq = sp.nreq, nopt = sp.nopt, npost = sp.npost, nkw = sp.nkw;
  const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", NULL) : NULL;
  int has_rest = sp.has_rest, has_kwrest = sp.has_kwrest;
  int npos = 0, kwsplat = 0, kwh = -1, psplat = 0;
  for (int a = 0; a < argc; a++) {
    NodeKind k = nt_kind(nt, argv[a]);
    if (k == NK_KeywordHashNode) kwh = argv[a];
    else if (k == NK_BlockArgumentNode) continue;
    else if (k == NK_SplatNode) psplat = 1;
    else npos++;
  }
  if (kwh >= 0 && nkw == 0 && !has_kwrest) {
    int ne0 = 0; const int *els0 = nt_arr(nt, kwh, "elements", &ne0);
    int lit = ne0 > 0;
    for (int e = 0; e < ne0 && lit; e++) lit = nt_kind(nt, els0[e]) != NK_AssocSplatNode;
    if (lit) {
      npos++;
      if (!psplat && npos < nreq + npost) return 0;
      return has_rest || npos <= nreq + npost + nopt;
    }
    if (kwh_only_spreads(nt, kwh)) {
      if (!psplat && npos + 1 < nreq + npost) return 0;
      return has_rest || npos <= nreq + npost + nopt;
    }
  }
  if (!psplat && npos < nreq + npost) return 0;
  if (!has_rest && npos > nreq + npost + nopt) return 0;
  int ne = 0;
  const int *els = kwh >= 0 ? nt_arr(nt, kwh, "elements", &ne) : NULL;
  for (int e = 0; e < ne; e++) {
    if (nt_kind(nt, els[e]) == NK_AssocSplatNode) { kwsplat = 1; continue; }
    int key = nt_ref(nt, els[e], "key");
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!kn) return 0;
    int known = has_kwrest;
    for (int i = 0; i < nkw && !known; i++) {
      const char *pn2 = nt_str(nt, kws[i], "name");
      if (pn2 && sp_streq(pn2, kn)) known = 1;
    }
    if (!known) return 0;
  }
  if (!kwsplat)
    for (int i = 0; i < nkw; i++) {
      if (nt_kind(nt, kws[i]) != NK_RequiredKeywordParameterNode) continue;
      const char *pn2 = nt_str(nt, kws[i], "name");
      int given = 0;
      for (int e = 0; e < ne && !given; e++) {
        int key = nt_ref(nt, els[e], "key");
        const char *kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
        if (kn && pn2 && sp_streq(kn, pn2)) given = 1;
      }
      if (!given) return 0;
    }
  if (nkw == 0 && !has_kwrest && ne > 0 && !kwsplat) return 0;
  return 1;
}

struct CgMemoEnt { char *key; int tag; int val; CgMemoEnt *next; };
#define CG_MEMO_BUCKETS 1024
static unsigned cg_memo_hash(const char *s, int tag) {
  return sp_strhash(s) ^ ((unsigned)tag * 2654435761u);
}
int cg_memo_get(Compiler *c, CgMemo *m, const char *key, int tag, int *val) {
  if (m->tab && m->touches && m->nt == c->nt && m->nscopes == c->nscopes && c->nt->count > m->count) {
    int hit = 0;
    for (int id = m->count; id < c->nt->count && !hit; id++) hit = m->touches(c, id);
    if (!hit) m->count = c->nt->count;
  }
  if (m->tab && (m->nt != c->nt || m->count != c->nt->count || m->nscopes != c->nscopes)) {
    for (int b = 0; b < CG_MEMO_BUCKETS; b++)
      for (CgMemoEnt *e = m->tab[b]; e; ) { CgMemoEnt *nx = e->next; free(e->key); free(e); e = nx; }
    free(m->tab); m->tab = NULL;
  }
  if (!m->tab) {
    m->tab = sp_xcalloc(CG_MEMO_BUCKETS, sizeof *m->tab);
    m->nt = c->nt; m->count = c->nt->count; m->nscopes = c->nscopes;
  }
  for (CgMemoEnt *e = m->tab[cg_memo_hash(key, tag) % CG_MEMO_BUCKETS]; e; e = e->next)
    if (e->tag == tag && sp_streq(e->key, key)) { *val = e->val; return 1; }
  return 0;
}
void cg_memo_put(CgMemo *m, const char *key, int tag, int val) {
  if (!m->tab) return;
  CgMemoEnt *e = sp_xmalloc(sizeof *e);
  e->key = sp_xstrdup(key); e->tag = tag; e->val = val;
  unsigned b = cg_memo_hash(key, tag) % CG_MEMO_BUCKETS;
  e->next = m->tab[b]; m->tab[b] = e;
}

static int re_lit_write_node(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  return k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode || k == NK_LocalVariableWriteNode ||
         k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
         k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableTargetNode;
}
int re_lit_node(Compiler *c, int nid) {
  if (nid < 0) return -1;
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, nid);
  if (ty_k == NK_NONE) return -1;
  if (ty_k == NK_RegularExpressionNode) return nid;
  int want_const = nt_kind_is_constant(ty_k);
  int want_local = ty_k == NK_LocalVariableReadNode && repr_as_ty(c, nid) == TY_REGEX;
  if (!want_const && !want_local) return -1;
  const char *nm = want_const ? const_key_at(c, nid) : nt_str(nt, nid, "name");
  if (!nm) return -1;
  static CgMemo memo = { .touches = re_lit_write_node };
  Scope *sc = want_local ? comp_scope_of(c, nid) : NULL;
  int tag = want_const ? 1 : sc ? 2 + (int)(sc - c->scopes) : 0;
  int got;
  if (cg_memo_get(c, &memo, nm, tag, &got)) return got;
  int found = -1;
  if (want_local) found = an_regex_local_lit(c, nid);
  for (int w = 0, at = -1, nk = 0; want_const && w < 2; w++) {
    const int *ks = nt_nodes_of_kind(nt, w ? NK_ConstantPathWriteNode : NK_ConstantWriteNode, &nk);
    for (int i = 0; i < nk; i++) {
      int k = ks[i];
      if (at >= 0 && k > at) break;
      const char *kn = const_key_at(c, k);
      if (!kn || !sp_streq(kn, nm)) continue;
      int v = nt_ref(nt, k, "value");
      const char *vn = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
      if (vn && is_freeze_name(vn)) v = nt_ref(nt, v, "receiver");
      if (v >= 0 && nt_kind(nt, v) == NK_RegularExpressionNode) { found = v; at = k; break; }
    }
  }
  cg_memo_put(&memo, nm, tag, found);
  return found;
}
const char *re_lit_src(Compiler *c, int nid) {
  nid = re_lit_node(c, nid);
  return nid < 0 ? NULL : nt_str(c->nt, nid, "unescaped");
}

int an_local_block(NodeTable *nt, int id) {
  const int *parent = nt_parents(nt);
  for (int p = parent[id]; p >= 0; p = parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_scope_owner_kind(k)) break;
    if (nt_is_block_kind(k)) return p;
  }
  return -1;
}

/* A block-local is fresh on each invocation, so closures created in
   different iterations can keep different values. */
void an_add_block_local(NodeTable *nt, int block, const char *name) {
  if (block < 0 || nt_scope_has_local(nt, block, name)) return;
  int n = 0;
  const char *const *locals = nt_scope_locals(nt, block, &n);
  const char **names = sp_xmalloc(((size_t)n + 1) * sizeof *names);
  for (int i = 0; i < n; i++) names[i] = locals[i];
  names[n] = name;
  nt_scope_locals_set(nt, block, names, n + 1);
  free(names);
}

/* ---- Pure Layer 1 queries (moved from codegen.c / codegen_util.c for #20000) ---- */

int node_may_be_null_nil(Compiler *c, int node) {
  switch (nt_kind(c->nt, node)) {
    case NK_StringNode: case NK_InterpolatedStringNode: case NK_XStringNode:
    case NK_ArrayNode: case NK_HashNode: case NK_RegularExpressionNode:
    case NK_InterpolatedRegularExpressionNode: case NK_IntegerNode:
    case NK_LambdaNode: case NK_SelfNode:
      return 0;
    /* a bare Array.new / Hash.new is as fresh as the literal */
    case NK_CallNode:
      return !node_is_empty_container(c, node);
    default:
      return 1;
  }
}

typedef struct { int *ix, *low, *stk, nstk, next; int8_t *acc; } CmSelfClsWalk;

int cm_self_cls_node(const Scope *s) { return s && s->is_cmethod && s->class_id >= 0 && s->body >= 0; }

int env_per_class(Compiler *c, const Scope *dm) {
  return dm && dm->env_host && (cplan_env_per_class_ok(c, dm->def_node) || (dm->is_cmethod && cplan_dsm_memo(c, dm->def_node)));
}

int dsm_memo_host(Compiler *c, int si) {
  int m = dsm_memo_companion(c, si);
  return m >= 0 && cplan_dsm_memo(c, c->scopes[m].def_node) && env_per_class(c, &c->scopes[m]) ? m : -1;
}

int cm_versioned(const Compiler *c, int si) {
  const Scope *s = &c->scopes[si];
  if (!s->is_cmethod || s->class_id < 0 || s->def_node < 0) return 0;
  const char *dn = nt_str(c->nt, s->def_node, "name");
  for (int q = 0; dn && q < c->nscopes; q++) {
    const Scope *o = &c->scopes[q];
    if (q == si || !o->is_cmethod || o->class_id != s->class_id || o->def_node < 0 || o->def_node == s->def_node) continue;
    const char *on = nt_str(c->nt, o->def_node, "name");
    if (on && sp_streq(on, dn)) return 1;
  }
  return 0;
}

int cm_civ_family(Compiler *c, int d, const char *nm, int *out, int cap) {
  ClassInfo *di = &c->classes[d];
  int dj = comp_class_ivar_index(di, nm);
  if (dj < 0) return 0;
  int n = 0;
  int any = d == comp_core_class(c, CORE_CLASS_REOPEN);
  TyKind dt = di->ivar_types[dj] == TY_UNKNOWN ? TY_INT : di->ivar_types[dj];
  int d_oint = civ_is_oint(c, d, dj);
  for (int k = 0; k < c->nclasses && n < cap; k++) {
    ClassInfo *ki = &c->classes[k];
    if (k == d || ki->is_builtin_const || ki->is_native_class || comp_class_is_module(c, ki)) continue;
    if (!any && !comp_class_at_or_below(c, ki->parent, d)) continue;
    int kj = comp_class_ivar_index(ki, nm);
    if (kj < 0) continue;
    TyKind kt = ki->ivar_types[kj] == TY_UNKNOWN ? TY_INT : ki->ivar_types[kj];
    if (dt != kt || d_oint != civ_is_oint(c, k, kj)) continue;
    out[n++] = k;
  }
  return n;
}

int cm_versioned_civ(Compiler *c, int si) {
  const Scope *s = &c->scopes[si];
  if (!s->is_cmethod || s->class_id < 0) return 0;
  const ClassInfo *di = &c->classes[s->class_id];
  int any = 0;
  for (int j = 0; j < di->nivars && !any; j++) any = comp_ivar_on(di, j, IVS_CLASS);
  if (!any || !cm_versioned(c, si)) return 0;
  int fam[1];
  for (int j = 0; j < di->nivars; j++)
    if (comp_ivar_on(di, j, IVS_CLASS) && cm_civ_family(c, c->scopes[si].class_id, di->ivars[j], fam, 1)) return 1;
  return 0;
}

static void cm_self_cls_visit(Compiler *c, CmSelfClsWalk *w, int si) {
  const Scope *s = &c->scopes[si];
  w->ix[si] = w->low[si] = ++w->next;
  w->stk[w->nstk++] = si;
  int reopen_entry = s->entry && s->class_id >= 0 &&
                     (s->class_id == comp_core_class(c, CORE_CLASS_REOPEN) || s->class_id == module_reopen_class(c));
  int ans = reopen_entry || class_reopen_own_cmethod(c, si) || cplan_kern_site_by_class(c, si) || env_per_class(c, s) || dsm_memo_host(c, si) >= 0 ||
            cm_versioned_civ(c, si),
      has_desc = 0;
  if (!ans) has_desc = cplan_rt_site(c, s->class_id) || comp_new_receivers(c, s->class_id) > 0 ||
                       s->class_id == comp_core_class(c, CORE_OBJECT) || s->class_id == comp_core_class(c, CORE_BASIC_OBJECT);
  if (has_desc) {
    for (int nid = 0; nid < c->nt->count && !(ans & 1); nid++) {
      if (c->nscope[nid] != si) continue;
      if (nt_kind(c->nt, nid) == NK_SelfNode) { ans |= 1; break; }
      if (comp_super_is_class_new(c, nid)) { ans |= 1; break; }
      if ((nt_is_super_kind(nt_kind(c->nt, nid))) && !cplan_core_hook(c, nid)) { ans |= 1; break; }
      if (nt_kind(c->nt, nid) == NK_CallNode && nt_ref(c->nt, nid, "receiver") < 0 &&
          (nt_name_is(c->nt, nid, SYM_NEW) || allocate_on_own_class(c, nid) >= 0)) { ans |= 1; break; }
      NodeKind ty_k = nt_kind(c->nt, nid);
      if (ty_k == NK_CallNode && (dedit_edit_call(c, nid) || vis_decl_call(c, nid) == VIS_DECL_SELF)) { ans |= 1; break; }
      if (ty_k == NK_CallNode && nt_ref(c->nt, nid, "receiver") < 0) {
        const char *nm = nt_str(c->nt, nid, "name");
        if (nm && (sp_streq(nm, "name") || is_bound_method_maker(nm))) ans |= 1;
        else if ((is_instance_method_list(nm) || is_method_defined_query(nm)) && call_target(c, nid, s->class_id, nm, CT_CMETHOD, NULL) < 0) {
          if (!elab_lists_class_value(c)) ans |= CM_SELF_LIST;
        }
        else if (nm) {
          int imi = call_target(c, nid, -1, nm, CT_INCLUDED, NULL);
          if (imi >= 0 && repr_self_boxed(c, imi)) { ans |= 1; break; }
          int cmi = call_target(c, nid, s->class_id, nm, CT_CMETHOD, NULL);
          if (cmi < 0 || cmi == si || !cm_self_cls_node(&c->scopes[cmi])) continue;
          int8_t *cm = c->an_util->cm_selfcls;
          if (cm[cmi] < 0 && !w->ix[cmi]) cm_self_cls_visit(c, w, cmi);
          if (cm[cmi] >= 0) ans |= cm[cmi];
          else if (w->low[cmi] < w->low[si]) w->low[si] = w->low[cmi];
        }
      }
    }
  }
  w->acc[si] = (int8_t)ans;
  if (w->low[si] != w->ix[si]) return;
  int top = w->nstk, k = top;
  do { k--; ans |= w->acc[w->stk[k]]; } while (w->stk[k] != si);
  int8_t *cm = c->an_util->cm_selfcls;
  for (int j = k; j < top; j++) cm[w->stk[j]] = (int8_t)ans;
  w->nstk = k;
}

int cmethod_takes_self_cls(Compiler *c, const Scope *s) {
  AnUtilCaches *au = an_util_caches(c);
  unsigned gen = nt_kind_gen(c->nt, NK_SelfNode);
  if (au->cm_selfcls_n != c->nscopes || (au->cm_selfcls_gen != gen && !elab_lists_class_value(c))) {
    free(au->cm_selfcls);
    au->cm_selfcls = (int8_t *)calloc((size_t)c->nscopes, 1);
    au->cm_selfcls_n = c->nscopes;
    au->cm_selfcls_gen = gen;
    if (!au->cm_selfcls) { au->cm_selfcls_n = -1; return 0; }
    for (int k = 0; k < c->nscopes; k++) au->cm_selfcls[k] = -1;
  }
  if (!au->cm_selfcls || !cm_self_cls_node(s)) return 0;
  int si = (int)(s - c->scopes);
  if (au->cm_selfcls[si] < 0) {
    size_t n = (size_t)c->nscopes;
    CmSelfClsWalk w = { sp_xcalloc(n, sizeof(int)), sp_xcalloc(n, sizeof(int)), sp_xcalloc(n, sizeof(int)), 0, 0, sp_xcalloc(n, 1) };
    if (w.ix && w.low && w.stk && w.acc) cm_self_cls_visit(c, &w, si);
    free(w.ix); free(w.low); free(w.stk); free(w.acc);
    if (au->cm_selfcls[si] < 0) return 0;
  }
  return au->cm_selfcls[si];
}

const BuiltinDisplayRow builtin_display_rows[BUILTIN_DISPLAY_COUNT + 1] = {
  { "Integer",   0, 0 },
  { "Float",     0, 0 },
  { "Symbol",    0, 0 },
  { "TrueClass", 0, 0 },
  { "FalseClass",0, 0 },
  { "NilClass",  0, 0 },
  { "Range",     0, 0 },
  { "Time",      0, 0 },
  { "MatchData", 0, 0 },
  { "Array",     1, 0 },
  { "Hash",      1, 0 },
  { "Regexp",    0, 1 },
  { "Rational",  0, 1 },
  { "Complex",   0, 1 },
  { "Proc",      0, 1 },
  { NULL,        0, 0 },
};

int builtin_display_mi(Compiler *c, int row, int inspect) {
  const BuiltinDisplayRow *r = &builtin_display_rows[row];
  if (inspect && r->to_s_only) return -1;
  const char *cls = r->cls, *nm = inspect ? "inspect" : "to_s";
  int k = comp_builtin_class_named(c, r->guarded ? "Object" : cls);
  if (k < 0) return -1;
  if (r->guarded) {
    if (!root_guard_serves(c, k, nm, cls)) return -1;
  } else {
    if (!class_is_builtin_reopen(c, k) || !cplan_builtin_overridden(c, cls, nm)) return -1;
  }
  mtab_enter(c);
  int mi = call_target(c, -1, k, nm, CT_METHODS | CT_SHARED, NULL);
  mtab_leave(c);
  if (mi < 0 || !c->scopes[mi].reachable || c->scopes[mi].yields) return -1;
  if (!r->guarded && c->scopes[mi].class_id != k) return -1;
  return mi;
}

int builtin_display_has_to_s(Compiler *c, const char *cls) {
  return builtin_display_has(c, cls, 0);
}

int builtin_display_has(Compiler *c, const char *cls, int inspect) {
  for (int r = 0; cls && builtin_display_rows[r].cls; r++)
    if (sp_streq(builtin_display_rows[r].cls, cls)) return builtin_display_mi(c, r, inspect) >= 0;
  return 0;
}

int builtin_display_any(Compiler *c) {
  AnUtilCaches *au = an_util_caches(c);
  if (au->bi_disp_ncls == c->nclasses && au->bi_disp_nsc == c->nscopes) return au->bi_disp_val;
  au->bi_disp_ncls = c->nclasses; au->bi_disp_nsc = c->nscopes;
  int val = 0;
  for (int r = 0; builtin_display_rows[r].cls && !val; r++)
    val = builtin_display_mi(c, r, 0) >= 0 || builtin_display_mi(c, r, 1) >= 0;
  au->bi_disp_val = val;
  return val;
}

/* ---- scope_is_shadowed (moved from codegen_util.c for #20000) ---- */

typedef struct { const char *name; int class_id, is_cm, used, any, d1, multi; } ShadowKey;
static unsigned shadow_hash(const char *nm, int cls, int cm) {
  return sp_strhash(nm) ^ ((unsigned)cls * 2654435761u) ^ (unsigned)cm;
}
static int scope_is_shadowed_scan(Compiler *c, int s);

static int scope_name_hidden(const Compiler *c, const Scope *sc) {
  if (scope_by_name_hidden(sc)) return 1;
  return sc->is_proc_form && sc->pf_source > 0 && sc->pf_source <= c->nscopes &&
         scope_by_name_hidden(&c->scopes[sc->pf_source - 1]);
}

static void shadow_tab_build(Compiler *c, int raw) {
  int n = c->nscopes;
  free(c->shadow.tab);
  c->shadow.tab = sp_xcalloc((size_t)(n > 0 ? n : 1), 1);
  size_t cap = 16; while (cap < (size_t)n * 2 + 2) cap *= 2;
  ShadowKey *tab = sp_xcalloc(cap, sizeof(ShadowKey));
  for (int k = n - 1; k >= 0; k--) {
    Scope *sc = &c->scopes[k];
    if (!sc->name || scope_name_hidden(c, sc)) continue;
    int cls, cm;
    if (raw) { cls = sc->class_id < 0 ? -1 : sc->class_id; cm = sc->is_cmethod; }
    else { int own_cm, own = comp_scope_own_class(c, k, &own_cm); cls = own < 0 ? -1 : own; cm = own_cm ? 1 : 0; }
    size_t i = shadow_hash(sc->name, cls, cm) & (cap - 1);
    while (tab[i].used && !(tab[i].class_id == cls && tab[i].is_cm == cm && sp_streq(tab[i].name, sc->name)))
      i = (i + 1) & (cap - 1);
    ShadowKey *e = &tab[i];
    if (!e->used) { e->used = 1; e->name = sc->name; e->class_id = cls; e->is_cm = cm; e->d1 = -1; }
    int def = sc->def_node >= 0 && nt_kind(c->nt, sc->def_node) == NK_DefNode ? sc->def_node : -1;
    if (cls >= 0) c->shadow.tab[k] = (unsigned char)e->any;
    else c->shadow.tab[k] = (unsigned char)(def >= 0 && e->d1 >= 0 && (e->d1 != def || e->multi));
    e->any = 1;
    if (cls < 0 && def >= 0) {
      if (e->d1 < 0) e->d1 = def;
      else if (e->d1 != def) e->multi = 1;
    }
  }
  free(tab);
  c->shadow.built = 1; c->shadow.n = n; c->shadow.raw = raw; c->shadow.gen = comp_scope_index_gen();
}

static int shadow_tab_extend(Compiler *c) {
  int n = c->nscopes;
  if (!c->shadow.built || c->shadow.n > n) return 0;
  for (int k = c->shadow.n; k < n; k++)
    if (c->scopes[k].name && !scope_name_hidden(c, &c->scopes[k])) return 0;
  unsigned char *t = sp_xrealloc(c->shadow.tab, (size_t)(n > 0 ? n : 1));
  memset(t + c->shadow.n, 0, (size_t)(n - c->shadow.n));
  c->shadow.tab = t;
  c->shadow.n = n;
  return 1;
}

int scope_is_shadowed(Compiler *c, int s) {
  if (c->scopes[s].c_name) return 0;
  if (c->scopes[s].replaced || c->scopes[s].entry) return !c->scopes[s].reachable;
  int src = proc_form_source(c, s);
  if (src >= 0 && c->scopes[src].replaced) return !c->scopes[src].reachable;
  int raw = !g_scopes_settled;
  if (raw && !comp_scope_index_is_frozen() && !c->ver_asking) return scope_is_shadowed_scan(c, s);
  if (!c->shadow.built || c->shadow.raw != raw || (raw && c->shadow.gen != comp_scope_index_gen()) ||
      (c->shadow.n != c->nscopes && !shadow_tab_extend(c)))
    shadow_tab_build(c, raw);
  return c->shadow.tab[s];
}

static int scope_is_shadowed_scan(Compiler *c, int s) {
  Scope *sc = &c->scopes[s];
  if (sc->c_name) return 0;
  if (!sc->name) return 0;
  if (sc->class_id < 0) {
    if (sc->def_node < 0 || nt_kind(c->nt, sc->def_node) != NK_DefNode) return 0;
    for (int k = s + 1; k < c->nscopes; k++) {
      Scope *o = &c->scopes[k];
      if (o->class_id < 0 && o->is_cmethod == sc->is_cmethod && o->name && !o->entry &&
          sp_streq(o->name, sc->name) && o->def_node >= 0 && o->def_node != sc->def_node &&
          nt_kind(c->nt, o->def_node) == NK_DefNode) return 1;
    }
    return 0;
  }
  for (int k = s + 1; k < c->nscopes; k++) {
    Scope *o = &c->scopes[k];
    if (o->class_id == sc->class_id && o->is_cmethod == sc->is_cmethod &&
        o->name && !scope_name_hidden(c, o) && sp_streq(o->name, sc->name)) return 1;
  }
  return 0;
}
