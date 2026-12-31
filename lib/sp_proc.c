/* sp_proc.c -- cold sp_Proc/sp_Curry ops (see sp_proc.h). 0 optcarrot uses. */
#include "sp_proc.h"
#include "sp_re.h"
#include "sp_exc.h"   /* sp_arity_check */
const char *sp_sym_inspect_name(const char *name);   /* lib/sp_str_cold.c */

/* A dup or clone keeps its lineage root (origin) for Proc#== and the hash,
   which compare roots by address: the root must live as long as any copy of
   it, or a new Proc allocated at the freed address would equal the copy. */
void sp_Proc_scan(void *p) { sp_Proc *pr = (sp_Proc *)p; if (pr->cap && pr->cap_scan) pr->cap_scan(pr->cap); if (pr->origin) sp_gc_mark(pr->origin); if (pr->self_set) sp_mark_rbval(pr->self_rb); if (pr->shape_of) sp_gc_mark(pr->shape_of); }
sp_Proc *sp_proc_new_meta(void *fn, void *cap, void (*cap_scan)(void *), sp_int arity, sp_bool lambda_p, sp_int param_count, const sp_sym *param_kinds, const sp_sym *param_names) { sp_Proc *p = (sp_Proc *)sp_gc_alloc(sizeof(sp_Proc), NULL, sp_Proc_scan); p->fn = fn; p->cap = cap; p->cap_scan = cap_scan; p->arity = arity; p->lambda_p = lambda_p; p->param_count = param_count; p->param_kinds = param_kinds; p->param_names = param_names; return p; }
/* Proc#dup / #clone: a fresh shallow copy (distinct identity; the capture
   environment is shared, like CRuby). dup drops the frozen flag, clone keeps
   it (#3048). */
sp_Proc *sp_proc_dup(sp_Proc *p, int keep_frozen) {
  if (!p) return p;
  SP_GC_ROOT(p);
  sp_Proc *r = (sp_Proc *)sp_gc_alloc(sizeof(sp_Proc), NULL, sp_Proc_scan);
  *r = *p;
  if (!keep_frozen) r->frozen = 0;
  r->origin = sp_proc_root(p);   /* share the lineage root so dup == original */
  return r;
}
sp_Proc *sp_proc_new(void *fn, void *cap, void (*cap_scan)(void *)) { return sp_proc_new_meta(fn, cap, cap_scan, 0, FALSE, 0, NULL, NULL); }
/* Call a proc with the sp_int-slot calling convention: argc values in args
   (NULL for none), the result in the return value or _sp_proc_poly_ret. The
   generated unit keeps this body for inlining (spinel_rt.h, SP_ARCHIVE_INLINE)
   and calls this one where it does not; the archive calls it too. A call that
   enters the body this way passes it no block. */
extern SP_TLS sp_Proc *_sp_proc_blk;   /* the generated unit's (spinel_rt.h) */
const sp_int sp_proc_noargs[16];
sp_int sp_proc_call(sp_Proc *p, sp_int argc, sp_int *args) { if (!p || !p->fn) return 0; _sp_proc_blk = NULL; if (!args) return ((sp_int (*)(void *, sp_int, sp_int *))p->fn)(p->cap, 0, SP_PROC_NOARGS); return ((sp_int (*)(void *, sp_int, sp_int *))p->fn)(p->cap, argc, args); }
/* A Proc as a boxed value: the program boxes one where it hands a proc on
   as a value, which allocated it already */
sp_RbVal sp_box_proc(void *p) { return sp_box_obj(p, SP_BUILTIN_PROC); }
sp_Proc *sp_proc_shape_from(sp_Proc *p, sp_RbVal v) {
  if (!p || v.tag != SP_TAG_OBJ || !v.v.p) return p;
  if (v.cls_id == SP_BUILTIN_PROC) { p->shape_of = (sp_Proc *)v.v.p; sp_gc_wb((void *)p); return p; }
  if (v.cls_id != SP_BUILTIN_METHOD) return p;
  SP_GC_ROOT(p);
  sp_BoundMethod *m = (sp_BoundMethod *)v.v.p; SP_GC_ROOT(m);
  /* (p is held by nothing but the caller's temp while this allocates) */
  p->shape_of = sp_proc_new_meta(NULL, m, sp_method_proc_scan, m->arity, TRUE, 0, NULL, NULL);
  sp_gc_wb((void *)p);
  return p;
}
sp_int sp_proc_arity(sp_Proc *p) { return p ? p->arity : 0; }
sp_bool sp_proc_lambda_p(sp_Proc *p) { return p ? p->lambda_p : FALSE; }
/* `lambda(&p)`: a lambda is answered as it is, a Proc a block made is refused, and so is no Proc */
sp_Proc *sp_lambda_of(sp_Proc *p) {
  if (!p) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  if (!p->lambda_p) sp_raise_cls("ArgumentError", "the lambda method requires a literal block");
  return p;
}
/* Proc#inspect: CRuby prints "#<Proc:0xADDR file:line (lambda)>", the file
   and line of the block or lambda it was built from (sp_proc_at), a
   Symbol's to_proc its name; one with neither (a Method's to_proc, a
   curry) prints the address alone. The String is BINARY, as CRuby's
   rb_block_to_s builds it. */
static const char *sp_proc_inspect_bin(const char *s) { sp_str_mark_binary((char *)s); return s; }
const char *sp_proc_inspect(sp_Proc *p) {SP_GC_ROOT(p);
  if (!p) return SPL("nil");
  /* (a Symbol's to_proc: its name, line -1, `#<Proc:0x...(&:upcase) (lambda)>`) */
  if (p->src_file && p->src_line < 0)
    return sp_proc_inspect_bin(sp_sprintf("#<Proc:0x%016llx(&%s) (lambda)>", (unsigned long long)(uintptr_t)p, sp_sym_inspect_name(p->src_file)));
  if (p->src_file && !(p->cap_scan == sp_method_proc_scan && p->cap))
    return sp_proc_inspect_bin(sp_sprintf(p->lambda_p ? "#<Proc:0x%016llx %s:%lld (lambda)>" : "#<Proc:0x%016llx %s:%lld>",
                      (unsigned long long)(uintptr_t)p, p->src_file, (long long)p->src_line));
  return sp_proc_inspect_bin(sp_sprintf(p->lambda_p ? "#<Proc:0x%016llx (lambda)>" : "#<Proc:0x%016llx>",
                    (unsigned long long)(uintptr_t)p));
}
/* Proc#to_s: inspect's String, or nil's "" for an absent block */
const char *sp_proc_to_s(sp_Proc *p) { return p ? sp_proc_inspect(p) : SPL(""); }
/* A curried Proc keeps its target's lambda-ness (#3052), as Proc#inspect
   shows it */
const char *sp_curry_inspect(sp_Curry *c) {SP_GC_ROOT(c);
  if (!c) return SPL("nil");
  return sp_sprintf(c->target && c->target->lambda_p ? "#<Proc:0x%016llx (lambda)>" : "#<Proc:0x%016llx>",
                    (unsigned long long)(uintptr_t)c);
}
/* Proc#parameters with an explicit mode. Kinds are stored canonically
   (lambda-style: a plain positional is "req"); printing for proc mode remaps
   req -> opt, which leaves defaulted positionals (stored "opt") and every
   non-positional kind untouched -- exactly CRuby's parameters(lambda:) rule.
   mode: 1 = lambda view, 0 = proc view, -1 = the receiver's own nature.
   req_id/opt_id are the generated TU's interned ids for those kinds. #2693 */
sp_PolyArray *sp_proc_parameters_ids(sp_Proc *p, int mode, sp_sym req_id, sp_sym opt_id) { SP_GC_ROOT(p);
  sp_PolyArray *r = sp_PolyArray_new();
  if (!p || p->param_count <= 0 || !p->param_kinds) return r;
  SP_GC_ROOT(r);
  int want_lambda = mode >= 0 ? mode : (p->lambda_p ? 1 : 0);
  for (sp_int i = 0; i < p->param_count; i++) {
    sp_sym k = p->param_kinds[i];
    if (!want_lambda && k == req_id) k = opt_id;
    sp_PolyArray *pair = sp_PolyArray_new();
    sp_PolyArray_push(pair, sp_box_sym(k));
    if (p->param_names && p->param_names[i] >= 0) sp_PolyArray_push(pair, sp_box_sym(p->param_names[i]));
    sp_PolyArray_push(r, sp_box_poly_array(pair));
  }
  return r;
}
sp_PolyArray *sp_proc_parameters(sp_Proc *p) { return sp_proc_parameters_ids(p, 1, 0, 0); }
/* (sp_proc.h) A lambda's arity off the stored kinds: its requireds and
   posts, one more for required keywords, negative where an optional, a rest
   or optional keywords alone widen it */
static const char *sp_proc_sym_text(sp_sym s) { return sp_sym_name_fn ? sp_sym_name_fn(s) : NULL; }
sp_int sp_proc_lambda_arity(sp_Proc *p) {
  if (!p || p->lambda_p || p->param_count <= 0 || !p->param_kinds) return p ? p->arity : 0;
  sp_int req = 0; int var = 0, kreq = 0, kopt = 0;
  for (sp_int i = 0; i < p->param_count; i++) {
    const char *k = sp_proc_sym_text(p->param_kinds[i]);
    if (!k) continue;
    if (!strcmp(k, "req")) req++;
    else if (!strcmp(k, "opt") || !strcmp(k, "rest")) var = 1;
    else if (!strcmp(k, "keyreq")) kreq = 1;
    else if (!strcmp(k, "key") || !strcmp(k, "keyrest")) kopt = 1;
  }
  req += kreq;
  return var || (kopt && !kreq) ? -(req + 1) : req;
}
/* (sp_proc.h) Kept per Proc for the life of the run: a Method holds the
   text it was given (sp_bm_parameters reads it), and a define_method's Proc
   is one value of the program's */
const char *sp_proc_lambda_params_text(sp_Proc *p) {
  static struct { sp_Proc *p; char *t; } memo[64];
  static int nmemo;
  for (int i = 0; i < nmemo; i++) if (memo[i].p == p) return memo[i].t;
  size_t cap = 1, len = 0;
  for (sp_int i = 0; p && i < p->param_count && p->param_kinds; i++) {
    const char *k = sp_proc_sym_text(p->param_kinds[i]);
    const char *n = p->param_names && p->param_names[i] >= 0 ? sp_proc_sym_text(p->param_names[i]) : NULL;
    cap += (k ? strlen(k) : 0) + (n ? strlen(n) + 1 : 0) + 1;
  }
  char *t = (char *)malloc(cap);
  if (!t) { fprintf(stderr, "spinel: out of memory\n"); abort(); }
  t[0] = 0;
  for (sp_int i = 0; p && i < p->param_count && p->param_kinds; i++) {
    const char *k = sp_proc_sym_text(p->param_kinds[i]);
    const char *n = p->param_names && p->param_names[i] >= 0 ? sp_proc_sym_text(p->param_names[i]) : NULL;
    len += (size_t)snprintf(t + len, cap - len, "%s%s%s%s", len ? " " : "", k ? k : "", n ? ":" : "", n ? n : "");
  }
  if (nmemo < 64) { memo[nmemo].p = p; memo[nmemo].t = t; nmemo++; }
  return t;
}
void sp_curry_scan(void *p) { sp_Curry *c = (sp_Curry *)p; if (c->target) sp_gc_mark(c->target); for (sp_int i = 0; i < c->nargs; i++) sp_mark_rbval(c->args[i]); }
sp_Curry *sp_curry_new(sp_Proc *p) {
  SP_GC_ROOT(p);  /* the target proc has no other root across this alloc */
  sp_Curry *c = (sp_Curry *)sp_gc_alloc(sizeof(sp_Curry), NULL, sp_curry_scan);
  c->target = p; c->nargs = 0;
  /* no count given: realize at the target's required-parameter count (CRuby's
     min arity; a negative arity encodes it as -req-1) */
  c->arity = p ? (p->arity < 0 ? -p->arity - 1 : p->arity) : 0;
  return c;
}
/* Proc#curry(n): the count overrides the default. CRuby validates n against
   a lambda's min..max arity at the curry call, before anything is applied.
   The min comes off the target's arity; the max only the compiler can see
   (an optional widens it, a rest lifts it), so the call site passes it in --
   max < 0 means unlimited-or-unknown, and the message then says "min+". */
sp_Curry *sp_curry_new_n(sp_Proc *p, sp_int n, sp_int max) {
  if (p && p->lambda_p) {
    sp_int min = p->arity < 0 ? -p->arity - 1 : p->arity;
    sp_int mx = max >= 0 ? max : (p->arity >= 0 ? p->arity : -1);
    /* the max is the compiler's guess from a visible parameter list; the min
       is the target's own truth. A guess below it names a different write of
       the same name -- trust the target, drop the guess. */
    if (mx >= 0 && mx < min) mx = -1;
    sp_arity_check(n, min, mx, NULL);
  }
  sp_Curry *c = sp_curry_new(p);
  c->arity = n < 0 ? 0 : n;
  return c;
}
/* curry with no count on a curried proc: another with the arguments so far, as CRuby makes one */
sp_Curry *sp_curry_copy(sp_Curry *c) {
  if (!c) return NULL;
  SP_GC_ROOT(c);
  size_t size = sizeof(sp_Curry) + sizeof(sp_RbVal) * (size_t)c->nargs;   /* (c itself is as large) */
  sp_Curry *n = (sp_Curry *)sp_gc_alloc(size, NULL, sp_curry_scan);
  memcpy(n, c, size);
  return n;
}
/* Each accumulated argument is stored boxed so a non-int arg (a String, an
   object, ...) keeps its type through the deferred call (#3183). */
sp_Curry *sp_curry_apply(sp_Curry *c, sp_RbVal arg) {
  if (!c) return NULL;
  SP_GC_ROOT_RBVAL(arg);
  /* root the source accumulator: in a chained apply it is only referenced
     from a C argument slot, and this allocation can collect */
  SP_GC_ROOT(c);
  sp_int k = c->nargs;
  if ((size_t)k >= (SIZE_MAX - sizeof(sp_Curry)) / sizeof(sp_RbVal)) {
    fprintf(stderr, "spinel: out of memory\n");
    abort();
  }
  sp_Curry *n = (sp_Curry *)sp_gc_alloc(sizeof(sp_Curry) + sizeof(sp_RbVal) * (size_t)(k + 1), NULL, sp_curry_scan);
  n->target = c->target; n->arity = c->arity; n->nargs = k + 1;
  for (sp_int i = 0; i < k; i++) n->args[i] = c->args[i];
  n->args[k] = arg;
  return n;
}

/* The arguments a splat gathered, appended at once: one accumulator however
   many there are. */
sp_Curry *sp_curry_apply_ary(sp_Curry *c, sp_PolyArray *args) {
  if (!c || !args || args->len == 0) return c;
  SP_GC_ROOT(c); SP_GC_ROOT(args);
  size_t k = (size_t)c->nargs, m = (size_t)args->len;
  if (m >= (SIZE_MAX - sizeof(sp_Curry)) / sizeof(sp_RbVal) - k) {
    fprintf(stderr, "spinel: out of memory\n");
    abort();
  }
  sp_Curry *n = (sp_Curry *)sp_gc_alloc(sizeof(sp_Curry) + sizeof(sp_RbVal) * (k + m), NULL, sp_curry_scan);
  n->target = c->target; n->arity = c->arity; n->nargs = (sp_int)(k + m);
  if (k) memcpy(n->args, c->args, sizeof(sp_RbVal) * k);
  memcpy(n->args + k, args->data, sizeof(sp_RbVal) * m);
  return n;
}

/* Method#to_proc: wrap the bound method in a Proc whose trampoline forwards
   through the (void *self, sp_int...) ABI (the arity dispatches the cast). */
void sp_bm_cap_scan(void *p) { sp_gc_mark(p); }
/* A Method's proc's capture is its Method, which answers the proc's
   #parameters too (sp_proc_parameters_of) */
void sp_method_proc_scan(void *p) { sp_gc_mark(p); }
/* Whether every fixed position of the stamped signature is a scalar-kind
   token (the TY_UNKNOWN wildcard 0 through TY_NIL 4; see abi_sig_token in
   codegen_call.c). A pointer token is 100000 + TyKind. The generic
   Method#to_proc trampoline has only the raw sp_int register args the proc
   ABI hands it and cannot check each argument's Ruby class the way a typed
   call site's sp_bm_legacy_abi_ok does, so a pointer-typed parameter would
   take an Integer argument as a raw address and dereference it -- e.g.
   `[obj.method(:str_method)][0].to_proc.call(1)` reached sp_str_length(1)
   and segfaulted (#4395). Decline such signatures here. */
static int sp_bm_sig_scalar_only(const char *sig, sp_int n) {
  if (!sig) return 0;
  for (sp_int k = 0; k < n; k++) {
    sp_int code = 0;
    for (int i = 0; i < 8; i++) code = code * 10 + (sig[8 * k + i] - '0');
    if (code >= 100000) return 0;
  }
  return 1;
}
sp_int sp_method_proc_tramp(void *cap, sp_int argc, sp_int *args) {
  sp_BoundMethod *m = (sp_BoundMethod *)cap;
  /* A bind site that could not resolve a target (`self.class.method(:m)`) has
     no callable address; dereferencing the NULL fn here segfaulted. Decline
     with the same NoMethodError a resolved-but-incompatible target gets. */
  if (!m || !m->fn) sp_raise_cls("NoMethodError", "undefined method 'call' for an instance of Method");
  /* The bind site's thunk, when there is one, takes any count it binds: it
     reads the boxed side-channel every caller publishes, converts each
     argument to the parameter's real C type, fills defaults and packs a
     rest, calls the target with its own signature and publishes the boxed
     result -- every shape the stamped lanes below accept and the ones they
     decline (#4542). A count outside its range is CRuby's ArgumentError,
     raised by the thunk in CRuby's words. The generated call arms try their
     stamped casts first and reach this trampoline only when those decline,
     so the thunk is the general lane, not the hot one. It reads an argument
     past the channel's slots from the call's wide store. */
  if (m->thunk && !m->unbound)
    return ((sp_int (*)(void *, sp_int, sp_int *))(uintptr_t)m->thunk)(cap, argc, args);
  /* A poly-ABI target (every slot an sp_RbVal; stamped at bind time) takes
     the boxed side-channel values directly -- the same values the scalar
     checks below read -- and publishes its boxed result. The raw sp_int
     `args` are the laundered copies and carry no class, so the boxed
     channel is the argument source here, exactly as in the legacy scalar
     gate. Beyond eight slots there is no cast spelled below; decline. */
  #define SP_BM_SET_PR(EXPR) (_pr = (EXPR))
  #define SP_BM_SET_RI(EXPR) (_ri = (EXPR))
  #define SP_BM_CALL_VOID(EXPR) (EXPR)
  #define SP_BM_DISPATCH_8(RET, AT, ARG, EMIT) do { \
    if (m->recv_bound) { \
      switch (argc) { \
        case 0: EMIT(((RET (*)(void *))(uintptr_t)m->fn)(m->self)); break; \
        case 1: EMIT(((RET (*)(void *, AT))(uintptr_t)m->fn)(m->self, ARG(0))); break; \
        case 2: EMIT(((RET (*)(void *, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1))); break; \
        case 3: EMIT(((RET (*)(void *, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2))); break; \
        case 4: EMIT(((RET (*)(void *, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3))); break; \
        case 5: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4))); break; \
        case 6: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5))); break; \
        case 7: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6))); break; \
        default: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7))); break; \
      } \
    } else { \
      switch (argc) { \
        case 0: EMIT(((RET (*)(void))(uintptr_t)m->fn)()); break; \
        case 1: EMIT(((RET (*)(AT))(uintptr_t)m->fn)(ARG(0))); break; \
        case 2: EMIT(((RET (*)(AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1))); break; \
        case 3: EMIT(((RET (*)(AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2))); break; \
        case 4: EMIT(((RET (*)(AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3))); break; \
        case 5: EMIT(((RET (*)(AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4))); break; \
        case 6: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5))); break; \
        case 7: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6))); break; \
        default: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7))); break; \
      } \
    } \
  } while (0)
  #define SP_BM_DISPATCH_16(RET, AT, ARG, EMIT) do { \
    if (m->recv_bound) { \
      switch (argc) { \
        case 0: EMIT(((RET (*)(void *))(uintptr_t)m->fn)(m->self)); break; \
        case 1: EMIT(((RET (*)(void *, AT))(uintptr_t)m->fn)(m->self, ARG(0))); break; \
        case 2: EMIT(((RET (*)(void *, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1))); break; \
        case 3: EMIT(((RET (*)(void *, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2))); break; \
        case 4: EMIT(((RET (*)(void *, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3))); break; \
        case 5: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4))); break; \
        case 6: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5))); break; \
        case 7: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6))); break; \
        case 8: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7))); break; \
        case 9: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8))); break; \
        case 10: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9))); break; \
        case 11: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10))); break; \
        case 12: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11))); break; \
        case 13: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12))); break; \
        case 14: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12), ARG(13))); break; \
        case 15: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12), ARG(13), ARG(14))); break; \
        default: EMIT(((RET (*)(void *, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(m->self, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12), ARG(13), ARG(14), ARG(15))); break; \
      } \
    } else { \
      switch (argc) { \
        case 0: EMIT(((RET (*)(void))(uintptr_t)m->fn)()); break; \
        case 1: EMIT(((RET (*)(AT))(uintptr_t)m->fn)(ARG(0))); break; \
        case 2: EMIT(((RET (*)(AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1))); break; \
        case 3: EMIT(((RET (*)(AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2))); break; \
        case 4: EMIT(((RET (*)(AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3))); break; \
        case 5: EMIT(((RET (*)(AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4))); break; \
        case 6: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5))); break; \
        case 7: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6))); break; \
        case 8: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7))); break; \
        case 9: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8))); break; \
        case 10: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9))); break; \
        case 11: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10))); break; \
        case 12: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11))); break; \
        case 13: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12))); break; \
        case 14: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12), ARG(13))); break; \
        case 15: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12), ARG(13), ARG(14))); break; \
        default: EMIT(((RET (*)(AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT, AT))(uintptr_t)m->fn)(ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8), ARG(9), ARG(10), ARG(11), ARG(12), ARG(13), ARG(14), ARG(15))); break; \
      } \
    } \
  } while (0)
  if (m->poly_abi) {
    if (m->unbound || argc < 0 || argc != m->poly_fixed || argc > 8)
      sp_raise_cls("NoMethodError", "undefined method 'call' for an instance of Method");
    /* The poly ABI shares the legacy stamp's ret kinds: a poly return takes
       the sp_RbVal cast, a void body the void cast (wasm checks the callee
       signature at the call), and every register kind the sp_int cast boxed
       by the stamp -- over BOXED argument slots read from the side-channel
       every caller publishes (the raw sp_int `args` are the laundered
       copies and carry no class). */
    #define PB(i) _sp_proc_poly_args[i]
    sp_RbVal _pr = sp_box_nil();
    if (m->legacy_ret == SP_BM_RET_POLY) {
      SP_BM_DISPATCH_8(sp_RbVal, sp_RbVal, PB, SP_BM_SET_PR);
    } else if (m->legacy_ret == SP_BM_RET_NIL) {
      SP_BM_DISPATCH_8(void, sp_RbVal, PB, SP_BM_CALL_VOID);
    } else {
      sp_int _ri = 0;
      SP_BM_DISPATCH_8(sp_int, sp_RbVal, PB, SP_BM_SET_RI);
      _pr = sp_bm_box_ret(m, sp_bm_norm_ret(m, _ri));
    }
    #undef PB
    _sp_proc_poly_ret = _pr;
    return 0;
  }
  /* A Method read out of a poly slot carries no call-site types, so this
     generic trampoline may only forward to a target whose stamped legacy ABI
     is callable at the exact fixed arity the C signature reads, and whose
     parameters are all scalar. Any other target -- a rest/optional/keyword
     parameter, a float/poly/by-value-struct parameter, a pointer-typed
     parameter (this route cannot check the argument's class), an unbound
     Method, or a mismatched argument count (the 16-slot proc ABI caps the
     count whatever legacy_fixed says) -- would take the sp_int register
     as the wrong C type: the callee prologue roots a garbage rest pointer
     (SP_GC_ROOT(lv_<rest>)) and the next collection dereferences it, or a
     pointer parameter dereferences an Integer, a SIGSEGV (#4395). The typed
     `.to_proc` path emits a per-signature trampoline and never reaches here,
     so declining here only affects a Method that travelled through a poly
     slot; raise the same NoMethodError the poly-call gate produces instead of
     reading garbage. */
  if (!m->legacy_int_abi || m->unbound || argc < 0 || argc > 16 || m->legacy_fixed > 16 ||
      (m->legacy_ret == SP_BM_RET_POLY && (argc > 8 || m->legacy_fixed > 8)) ||
      (m->legacy_rest ? argc < m->legacy_fixed : argc != m->legacy_fixed) ||
      !sp_bm_sig_scalar_only(m->legacy_sig, m->legacy_fixed))
    sp_raise_cls("NoMethodError", "undefined method 'call' for an instance of Method");
  /* The raw sp_int slots carry no class, so the trampoline alone cannot tell
     a pointer/float/string argument from an Integer; the boxed side-channel
     every caller publishes (the poly spread loop, the generated proc call,
     the runtime block invokers) can. Reject an argument whose scalar kind
     does not match its stamped slot, the same way sp_bm_legacy_abi_ok does at
     a statically-typed call site -- `[obj.method(:m)][0].call(a_string)` and
     its `.to_proc`/spread forms otherwise fed the String pointer into an
     sp_int parameter. The exact match is also what keeps a `false` argument
     from reaching an int-inferred parameter: the raw slot would be 0, which
     is TRUTHY as a Ruby Integer, so `x ? a : b` would answer the true branch
     where CRuby answers the false one. Decline the kind change instead of
     answering it wrong. */
  for (sp_int i = 0; i < argc && i < m->legacy_fixed; i++)
    if (!sp_bm_sig_pos_scalar_ok(sp_bm_boxed_scalar_token(_sp_proc_poly_args[i]), m->legacy_sig, i))
      sp_raise_cls("NoMethodError", "undefined method 'call' for an instance of Method");
  /* A proc publishes its result through the boxed side-channel, which every
     generated proc body writes; this trampoline only returned it, so a caller
     reading the slot saw a stale value (#3692). A poly-returning target
     answers a 16-byte sp_RbVal; a nil-returning target is a C void function
     (wasm checks the callee's signature at the call and traps); any other
     target returns sp_int. */
  #define A(i) args[i]
  if (m->legacy_ret == SP_BM_RET_POLY) {
    sp_RbVal _pr = sp_box_nil();
    SP_BM_DISPATCH_8(sp_RbVal, sp_int, A, SP_BM_SET_PR);
    _sp_proc_poly_ret = _pr;
    return 0;
  }
  if (m->legacy_ret == SP_BM_RET_NIL) {
    SP_BM_DISPATCH_16(void, sp_int, A, SP_BM_CALL_VOID);
    _sp_proc_poly_ret = sp_box_nil();
    return 0;
  }
  sp_int _ri = 0;
  SP_BM_DISPATCH_16(sp_int, sp_int, A, SP_BM_SET_RI);
  #undef A
  #undef SP_BM_DISPATCH_16
  #undef SP_BM_DISPATCH_8
  #undef SP_BM_CALL_VOID
  #undef SP_BM_SET_RI
  #undef SP_BM_SET_PR
  sp_int _r = sp_bm_norm_ret(m, _ri);
  _sp_proc_poly_ret = sp_bm_box_ret(m, _r);
  return _r;
}
/* A Proc made from a Method keeps what a builtin matches from its caller */
sp_int sp_method_proc_entry(void *cap, sp_int argc, sp_int *args) {
  sp_re_frame rf SP_CLEANUP(sp_re_frame_pop);
  if (sp_re_track_last) sp_re_frame_push(&rf); else rf.kind = 2;
  return sp_method_proc_tramp(cap, argc, args);
}
sp_Proc *sp_method_to_proc(sp_BoundMethod *m) {
  SP_GC_ROOT(m);   /* `&method(:m)` hands over a Method nothing else holds */
  /* (the proc's arity is the Method's: CRuby's method(:m).to_proc.arity) */
  return sp_proc_new_meta((void *)sp_method_proc_entry, m, sp_method_proc_scan, m->arity, TRUE, 0, NULL, NULL);
}
/* For Signal.trap (lib/sp_cold.c): a Method handler's proc, a proc around a
   C function, and the Method a handler proc was made from */
sp_Proc *sp_proc_of_method(void *m) { return sp_method_to_proc((sp_BoundMethod *)m); }
sp_Proc *sp_proc_of_cfn(void *fn) { return sp_proc_new(fn, NULL, NULL); }
void *sp_proc_bound_method(sp_Proc *p) { return p && p->fn == (void *)sp_method_proc_entry ? p->cap : NULL; }
/* Bound Method object: `obj.method(:foo)` / `method(:foo)`. `self` is the
   bound receiver (NULL for a top-level method), `fn` the function address
   (cast to the right signature at the call site), `name` the method name
   (a string literal). `self_kind` says whether `self` is a reference
   the collector should follow, and of which kind. */
void sp_BoundMethod_scan(void *p) {
  sp_BoundMethod *m = (sp_BoundMethod *)p;
  /* A boxed receiver can supply the class name at run time. The
     description survives unbind, even when there is no self to mark. */
  sp_mark_string(m->desc);
  sp_mark_string(m->desc_tpl);
  if (!m->self) return;
  /* (a self of a builtin the collector does not allocate, a Regexp, is no object to mark, as sp_mark_rbval
     leaves it) */
  if (m->self_kind == SP_BM_SELF_OBJ && (m->self_cls == SP_BUILTIN_REGEX || m->self_cls == SP_BUILTIN_FOREIGN_PTR ||
                                         m->self_cls == SP_BUILTIN_ARGF || m->self_cls == SP_BUILTIN_ENV))
    return;
  if (m->self_kind == SP_BM_SELF_OBJ || m->self_kind == SP_BM_SELF_RBVAL) sp_gc_mark(m->self);
  else if (m->self_kind == SP_BM_SELF_STR || m->self_kind == SP_BM_SELF_CLASS) sp_mark_string((const char *)m->self);
}

extern const char *(*sp_class_display_fn)(sp_Class);

/* A Method's rendering with its run-time parts: \x02<class id>; is a Class.new class as Class#inspect
   writes it, \x03<class name>\x04 the receiver as Object#inspect writes it (a singleton method's owner) */
const char *sp_bm_desc_tpl(void *bmp) {
  sp_BoundMethod *bm = (sp_BoundMethod *)bmp;
  if (!bm->desc_tpl) return sp_sprintf("#<Method: %s>", bm->name ? bm->name : "?");
  SP_GC_ROOT(bm);   /* (sp_class_display_fn allocates, and a fresh Method's caller holds it nowhere else) */
  const char *d = bm->desc_tpl + 1; void *self = bm->self;   /* (past the \x01 that marks it) */
  size_t cap = strlen(d) + 160, n = 0;
  char *out = (char *)malloc(cap);
  if (!out) sp_oom_die();
  for (const char *p = d; *p;) {
    const char *add = NULL; size_t al = 0;
    if (*p == 2) {
      char *e; long id = strtol(p + 1, &e, 10);
      add = sp_class_display_fn ? sp_class_display_fn((sp_Class){(sp_int)id, NULL}) : "#<Class:0x0>";
      al = strlen(add); p = *e == ';' ? e + 1 : e;
    }
    else if (*p == 3) {
      const char *e = strchr(p + 1, 4);
      size_t cl = e ? (size_t)(e - p - 1) : strlen(p + 1);
      char tail[32];
      size_t tl = (size_t)snprintf(tail, sizeof tail, ":0x%016llx>", (unsigned long long)(uintptr_t)self);
      size_t need = 2 + cl + tl;
      if (n + need + 1 > cap) {
        cap = (n + need + 1) * 2;
        char *nb = (char *)realloc(out, cap);
        if (!nb) { free(out); sp_oom_die(); }
        out = nb;
      }
      memcpy(out + n, "#<", 2);
      memcpy(out + n + 2, p + 1, cl);
      memcpy(out + n + 2 + cl, tail, tl);
      n += need;
      p = e ? e + 1 : p + 1 + cl;
      continue;
    }
    else { add = p; al = 1; p++; }
    if (n + al + 1 > cap) {
      cap = (n + al + 1) * 2;
      char *nb = (char *)realloc(out, cap);
      if (!nb) { free(out); sp_oom_die(); }
      out = nb;
    }
    memcpy(out + n, add, al); n += al;
  }
  out[n] = 0;
  if (bm->unbound && strncmp(out, "#<Method: ", 10) == 0) {
    if (n + 8 > cap) {
      cap = n + 8;
      char *nb = (char *)realloc(out, cap);
      if (!nb) { free(out); sp_oom_die(); }
      out = nb;
    }
    memmove(out + 17, out + 10, n - 10 + 1);
    memcpy(out, "#<UnboundMethod: ", 17);
  }
  const char *r = sp_sprintf("%s", out);
  free(out);
  return r;
}
