/* bop_gen.c -- generate Fluxpinel builtin wrappers from spinel's bop_rows[].

   This file includes src/builtin_ops.c, so it reads the static table and
   ty_traits[] of the spinel checkout directly. Build:

     cc -std=gnu11 -I$SPINEL/src -o bop_gen bop_gen.c \
        $SPINEL/src/types.c $SPINEL/src/builtin_names.c

   Usage: bop_gen OUT.c MANIFEST.tsv

   Each BOPE_TEMPLATE row becomes one wrapper per receiver variant:

     sp_RbVal fx_bop_N(sp_RbVal recv, sp_RbVal *argv);

   The wrapper unboxes the receiver and the arguments, evaluates the
   template and boxes the result, with the spellings of ty_traits[]. A
   String argument goes through fx_bop_str, which checks its class. A row
   that needs a fact only the compiler has (a family temp, an argument of
   no single kind, ...) is skipped, and the manifest names the reason.

   Manifest columns: id, row, recv, name, variant, status, reason. The id is
   the wrapper number for status "gen", and -1 for the other statuses:
   "skip" (a template row the generator cannot expand), "emitter" (a row
   with a special codegen emitter) and "none" (a row that only types the
   call; codegen emits it in hand-written code). */

#include "builtin_ops.c"

/* types.c reads this flag of the analysis (src/analyze.c). */
int g_infer_optimistic = 0;
/* builtin_names.c reads this flag of the analysis (src/analyze_infer.c)
   in is_boxed_self_class_name, which the generator does not call. */
int g_range_self_boxed = 0;

/* builtin_names.c calls these lookups of the analysis (src/analyze_util.c,
   src/codegen_call.c) only in builtin_default_cmp, is_toplevel_const_name,
   is_constless_builtin_name, builtin_every_object_answers and
   builtin_class_id_answers, which the generator does not call. */
int builtin_class_id(const char *name) { (void)name; abort(); }
int is_builtin_class_name(const char *n) { (void)n; abort(); }
int is_builtin_module_name(const char *n) { (void)n; abort(); }
int is_builtin_exception_name(const char *n) { (void)n; abort(); }
int builtin_class_parent_id(int id) { (void)id; abort(); }
/* fresh_array_builtin_name asks str_in (src/analyze_util.c), a lookup of a
   name in a NULL-ended list; the generator does not call it either */
int str_in(const char *s, const char *const *set) { (void)s; (void)set; abort(); }
/* builtin_method_answers asks sp_feature_required (src/compiler.h) which
   libraries the program requires; the generator does not call it either */
int sp_feature_required(const char *name) { (void)name; abort(); }
/* bmt_loaded asks sp_features_required_count (src/compiler.h) how many
   libraries the program requires; the generator does not call it either */
int sp_features_required_count(void) { abort(); }
/* bop_find asks sp_feature_enabled (src/spinel_parse.c) whether the program
   has a library's row; the generator walks bop_rows and never calls bop_find */
int sp_feature_enabled(const char *name) { (void)name; abort(); }

typedef struct {
  TyKind recv;     /* the concrete receiver kind */
  const char *A;   /* $A: sp_<A>Array_* prefix, or NULL */
  const char *H;   /* $H: sp_<H>Hash_* prefix, or NULL */
  TyKind elem;     /* the element kind of an Array, or TY_UNKNOWN */
} Variant;

typedef struct { char *p; size_t len, cap; } Str;

static void str_putn(Str *s, const char *t, size_t n) {
  if (s->len + n + 1 > s->cap) {
    s->cap = (s->len + n + 1) * 2;
    s->p = realloc(s->p, s->cap);
  }
  memcpy(s->p + s->len, t, n);
  s->len += n;
  s->p[s->len] = 0;
}
static void str_puts(Str *s, const char *t) { str_putn(s, t, strlen(t)); }
static void str_printf(Str *s, const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  str_putn(s, buf, (size_t)n);
}

static int g_temp;
/* the kinds the wrapper takes for arguments 0 and 1: the row's, or fewer
   when the expansion of $e serves only one of them */
static BopKinds g_arg_kinds[2];

/* ty_traits_render: $e is the expression, $t the first temp of the form */
static void render(Str *s, const char *cell, const char *expr) {
  int tb = 0;
  for (const char *p = cell; *p; p++) {
    if (p[0] == '$' && p[1] == 'e') { str_puts(s, expr); p++; continue; }
    if (p[0] == '$' && p[1] == 't') { if (!tb) tb = ++g_temp; str_printf(s, "%d", tb); p++; continue; }
    str_putn(s, p, 1);
  }
}

/* The one kind of a BopKinds set, or TY_UNKNOWN for none or several. */
static TyKind single_kind(BopKinds ks) {
  if (!ks || (ks & (ks - 1))) return TY_UNKNOWN;
  TyKind k = 0;
  while (!(ks & 1)) { ks >>= 1; k++; }
  return k;
}

/* BOPE_TEMPLATE reads String receivers and $e operands as bytes, even
   when a String slot stores a handle. Keep the declaration and unbox
   together. BOPF_RET_HANDLE describes results independently. */
static const TyTraits *template_input(TyKind k) {
  static const TyTraits bytes = { .ctype = "const char *", .unbox = "sp_poly_unbox_s($e)" };
  return k == TY_STRING ? &bytes : ty_traits_of(k);
}

/* Renders the unbox of `expr` into kind k. Answers 0 when k has no row. */
static int unbox(Str *s, TyKind k, const char *expr) {
  if (k == TY_POLY) { str_puts(s, expr); return 1; }
  const TyTraits *tr = template_input(k);
  if (!tr || !tr->unbox) return 0;
  render(s, tr->unbox, expr);
  return 1;
}

/* Expands the template of op for variant v into s. Answers NULL, or the
   reason the row needs a compiler fact. *oint is set when the template
   leaves its result as an sp_oint / sp_ofloat ($< ... $>). */
static const char *expand(Str *s, const BuiltinOp *op, const Variant *v, int *oint) {
  static const char tnames[] = "tuvwxyz";
  int tn[7] = { 0 };
  *oint = 0;
  for (int k = 0; k < 7; k++) {
    char pat[3] = { '$', tnames[k], 0 };
    if (strstr(op->arg, pat)) tn[k] = ++g_temp;
  }
  for (const char *p = op->arg; *p; p++) {
    if (p[0] != '$' || !p[1]) { str_putn(s, p, 1); continue; }
    char c = p[1];
    int n = p[2] >= '0' && p[2] <= '9' ? p[2] - '0' : -1;
    const char *tk = strchr(tnames, c);
    char arg[32];
    if (n >= 0) snprintf(arg, sizeof arg, "argv[%d]", n);
    switch (c) {
    case 'r': str_puts(s, "r"); p++; continue;
    case 'h': str_puts(s, "r"); p++; continue;   /* the held receiver: r is a local already */
    case 'g': str_printf(s, "r; SP_GC_ROOT(_t%d); ", tn[0]); p++; continue;
    case '<': case '>': *oint = 1; p++; continue;
    case 'O':
      str_puts(s, v->recv == TY_INT_ARRAY || v->recv == TY_FLOAT_ARRAY ? "_o" : "");
      p++; continue;
    case 'N':
      if (v->recv == TY_INT) str_puts(s, "sp_oint_of(r)");
      else if (v->recv == TY_FLOAT) str_puts(s, "sp_ofloat_of(r)");
      else return "$N on a non-numeric receiver";
      p++; continue;
    case 'A': if (!v->A) return "$A without an Array variant"; str_puts(s, v->A); p++; continue;
    /* $Y: the class id that a FrozenError of the Array names. The wrapper
       has the boxed receiver, whose id is that of a subclass instance too. */
    case 'Y': str_puts(s, "(int)recv.cls_id"); p++; continue;
    case 'H': if (!v->H) return "$H without a Hash variant"; str_puts(s, v->H); p++; continue;
    case 'K': {
      const TyTraits *tr = ty_traits_of(v->recv);
      if (!tr || !tr->hash_id) return "$K without a hash id";
      str_puts(s, tr->hash_id); p++; continue;
    }
    /* $C: the suffix of a literal case map option. A wrapper maps with no option. */
    case 'C': p++; continue;
    case 'T': return "$T (family temp)";
    case 'B': case 'E': return "$B/$E (String Range handle)";
    case 'R': return "$R";
    case '[': return "$[";
    default: break;
    }
    if (tk && n < 0) { str_printf(s, "%d", tn[tk - tnames]); p++; continue; }
    if (n < 0) return "unknown placeholder";
    switch (c) {
    case 'b': str_puts(s, arg); break;
    /* an Integer argument of the walker is of any kind: the checked read
       raises the TypeError of CRuby, where the unbox of the compiler reads
       a String or a Symbol as a number */
    case 'i': case 'o': str_printf(s, "sp_poly_arg_int_chk(%s)", arg); break;
    /* an Array mutator's index: the receiver in _t$t raises FrozenError
       before the index converts */
    case 'k':
      if (!tn[0]) return "$k without _t$t";
      str_printf(s, "({ if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, (int)recv.cls_id); "
                 "sp_poly_arg_int_chk(%s); })", tn[0], tn[0], tn[0], arg);
      break;
    case 'f': unbox(s, TY_FLOAT, arg); break;
    case 's': str_printf(s, "fx_bop_str(%s)", arg); break;
    case 'c': str_printf(s, "sp_poly_as_complex(%s)", arg); break;
    case 'q': str_printf(s, "sp_poly_as_rational(%s)", arg); break;
    case 'F': return "$F (Float coercion)";
    case 'e': {
      if (n < 0 || n > 1) return "$e of no single kind";
      /* an index span: a Range or a Float Range (sp_range_ix). The wrapper
         takes the Range; a Float Range takes the general path. */
      if (g_arg_kinds[n] == (BOP_K(TY_RANGE) | BOP_K(TY_FLOAT_RANGE))) g_arg_kinds[n] = BOP_K(TY_RANGE);
      TyKind k = single_kind(g_arg_kinds[n]);
      if (k == TY_UNKNOWN) return "$e of no single kind";
      if (k == TY_INT) { str_printf(s, "sp_poly_arg_int_chk(%s)", arg); break; }
      if (!unbox(s, k, arg)) return "$e of a kind with no unbox";
      break;
    }
    default: return "unknown placeholder";
    }
    p += 2;
  }
  return NULL;
}

/* The kind the call answers for variant v, or TY_UNKNOWN. */
static TyKind result_kind(const BuiltinOp *op, const Variant *v) {
  if (op->result == BOPR_SELF) return v->recv;
  if (op->result == BOPR_ELEM) return v->elem;
  /* an Integer, nil on a miss: the template leaves an sp_oint ($< ... $>) */
  if (op->result == BOPR_ARRAY_INDEX) return TY_INT;
  if ((int)op->result < 0) return TY_UNKNOWN;
  return op->result;
}

/* Boxes expr of kind k into s. Answers NULL, or the reason it cannot. */
static const char *box(Str *s, TyKind k, int oint, const char *expr) {
  if (k == TY_UNKNOWN) return "result of no kind";
  if (k == TY_POLY) { str_puts(s, expr); return NULL; }
  if (k == TY_NIL) { str_printf(s, "({ (void)(%s); sp_box_nil(); })", expr); return NULL; }
  /* Some runtime helpers answer an sp_oint / sp_ofloat where the row says
     Integer / Float (IO#getbyte). Only the C type tells, so box by it. */
  if (k == TY_INT) { str_printf(s, "FX_BOX_INT(%s)", expr); return NULL; }
  if (k == TY_FLOAT) { str_printf(s, "FX_BOX_FLOAT(%s)", expr); return NULL; }
  /* A String the call made (upcase, b, pack) is a new String that the
     caller may change: a new handle over the heap bytes, as spinel boxes
     one it keeps. A static or frozen answer stays a frozen String. */
  if (k == TY_STRING) { str_printf(s, "sp_box_str_new(%s)", expr); return NULL; }
  const TyTraits *tr = ty_traits_of(k);
  if (!tr) return "result kind with no box";
  /* box_nil names a function (sp_box_oint); box_text renders $e */
  if (oint && tr->box_nil) { str_printf(s, "%s(%s)", tr->box_nil, expr); return NULL; }
  if (!tr->box_text) return "result kind with no box";
  if (ty_is_hash(k) && k != TY_POLY_POLY_HASH) {
    str_puts(s, "fx_bop_poly_hash(recv, ");
    render(s, tr->box_text, expr);
    str_puts(s, ")");
    return NULL;
  }
  if (ty_is_prim_array(k)) {
    str_puts(s, "fx_bop_poly_arr(recv, ");
    render(s, tr->box_text, expr);
    str_puts(s, ")");
    return NULL;
  }
  render(s, tr->box_text, expr);
  return NULL;
}

/* Boxes expr, the sp_String * of a row with BOPF_RET_HANDLE (b, to_s of a
   Symbol, an end of a String Range), into s: the handle is the String, and
   a NULL one is nil. */
static void box_handle(Str *s, const char *expr) {
  str_printf(s, "({ sp_String *h_ = (%s); h_ ? sp_box_obj(h_, SP_BUILTIN_STRBUF) : sp_box_nil(); })", expr);
}

/* What the lookup table says about each wrapper. */
typedef struct {
  const char *recv, *name, *variant;
  int argc_min, argc_max;
  unsigned long long arg0, arg1;
  const char *feature;   /* the library whose require gives the row (io/console), or NULL */
} Wrapper;
#define MAX_WRAPPERS 4096
static Wrapper wrappers[MAX_WRAPPERS];

static int variants_of(TyKind recv, Variant *out) {
  if (recv == BOP_ANY_ARRAY) {
    out[0] = (Variant){ TY_INT_ARRAY, "Int", NULL, TY_INT };
    out[1] = (Variant){ TY_FLOAT_ARRAY, "Float", NULL, TY_FLOAT };
    out[2] = (Variant){ TY_STR_ARRAY, "Str", NULL, TY_STRING };
    out[3] = (Variant){ TY_POLY_ARRAY, "Poly", NULL, TY_POLY };
    return 4;
  }
  if (recv == BOP_ANY_HASH) {
    int n = 0;
    for (int k = 0; k < TY_TRAITS_N; k++)
      if (ty_is_hash((TyKind)k)) out[n++] = (Variant){ (TyKind)k, NULL, ty_hash_cname((TyKind)k), TY_UNKNOWN };
    return n;
  }
  if ((int)recv < 0) return 0;
  out[0] = (Variant){ recv, NULL, NULL, TY_UNKNOWN };
  return 1;
}

/* Whether the body of a wrapper calls a runtime function that parks the
   green thread (a read of a socket, a wait on a Thread or a Mutex): the
   wrapper then gives up the walker lock for the call. The names are
   prefixes: sp_File_gets takes sp_File_gets_limit too. tools/park_audit.rb
   checks the wrappers against the runtime (make park-audit). */
static int parks(const char *body) {
  static const char *const names[] = {
    "sp_File_gets", "sp_File_getc", "sp_File_getbyte", "sp_File_readbyte", "sp_File_readchar",
    "sp_File_eof_p", "sp_File_read", "sp_File_flock", "sp_File_write", "sp_File_puts", "sp_File_putc",
    "sp_File_syswrite", "sp_File_fcntl", "sp_File_ioctl", "sp_File_close(", "sp_File_close_half",
    "sp_File_pread", "sp_File_pwrite", "sp_File_open", "sp_File_reopen", "sp_io_copy_stream", "sp_io_select", "sp_io_wait",
    "sp_net_", "sp_sock_", "sp_addrinfo_",
    "sp_Thread_join", "sp_Thread_value", "sp_Thread_run", "sp_Thread_pass", "sp_Mutex_lock", "sp_Mutex_sleep",
    "sp_CondVar_wait", "sp_Queue_pop", "sp_Queue_push", "sp_sleep", "sp_process_waitpid", "sp_sched_wait_child",
    NULL
  };
  for (int i = 0; names[i]; i++)
    if (strstr(body, names[i])) return 1;
  return 0;
}

/* The arity of a Method#parameters list as builtin_arity.inc's BAP writes
   it ("req opt:x rest key:y"), as CRuby counts it: the required ones, and
   one for required keywords; negative past an optional part */
static int bap_arity(const char *ps) {
  int req = 0, keyreq = 0, opt = 0, optkw = 0;
  for (const char *p = ps; *p;) {
    size_t n = strcspn(p, ": ");
    if (n == 3 && !strncmp(p, "req", 3)) req++;
    else if (n == 6 && !strncmp(p, "keyreq", 6)) keyreq = 1;
    else if ((n == 3 && !strncmp(p, "opt", 3)) || (n == 4 && !strncmp(p, "rest", 4))) opt = 1;
    else if ((n == 3 && !strncmp(p, "key", 3)) || (n == 7 && !strncmp(p, "keyrest", 7))) optkw = 1;
    p += strcspn(p, " ");
    while (*p == ' ') p++;
  }
  int min = req + keyreq;
  return opt || (!keyreq && optkw) ? -(min + 1) : min;
}

/* Method#arity of the builtin methods, from builtin_arity.inc: side 0 an
   instance method (BAI, BAM: CRuby's own answer; BAP: from its
   parameters), 1 a class method: a BAC row of one fixed count whose
   keyword hash counts as a positional (BACK), so that it takes no
   keywords, other than new, which hands its arguments to initialize */
static int back_row(const char *c, const char *m) {
#define BACK(k, n) if (!strcmp(c, k) && !strcmp(m, n)) return 1;
#define BAK(...)
#define BAKT(...)
#define BAP(...)
#define BAL(...)
#define BALC(...)
#define BALK(...)
#define BAS(...)
#define BAI(...)
#define BAM(...)
#define BAC(...)
#include "builtin_arity.inc"
#undef BACK
  return 0;
}
static void emit_arity_table(FILE *out) {
  fputs("\ntypedef struct { const char *cls, *name; int side, arity; } FxArity;\n"
        "static const FxArity fx_arity_table[] = {\n", out);
#define BACK(...)
#undef BAP
#undef BAI
#undef BAM
#undef BAC
#define BAI(c, m, a, ...) fprintf(out, "  { \"%s\", \"%s\", 0, %d },\n", c, m, a);
#define BAM(c, m, a) fprintf(out, "  { \"%s\", \"%s\", 0, %d },\n", c, m, a);
#define BAP(c, m, ps, cfn) fprintf(out, "  { \"%s\", \"%s\", 0, %d },\n", c, m, bap_arity(ps));
#define BAC(c, m, lo, hi, ...) \
  if ((lo) >= 0 && (lo) == (hi) && strcmp(m, "new") && back_row(c, m)) fprintf(out, "  { \"%s\", \"%s\", 1, %d },\n", c, m, lo);
#include "builtin_arity.inc"
#undef BAK
#undef BACK
#undef BAKT
#undef BAP
#undef BAL
#undef BALC
#undef BALK
#undef BAS
#undef BAI
#undef BAM
#undef BAC
  fputs("  { 0, 0, 0, 0 }\n};\n", out);
}

int main(int argc, char **argv) {
  if (argc != 3) { fprintf(stderr, "usage: bop_gen OUT.c MANIFEST.tsv\n"); return 2; }
  FILE *out = fopen(argv[1], "w"), *man = fopen(argv[2], "w");
  if (!out || !man) { perror("bop_gen"); return 1; }
  fputs("/* Generated by fluxpinel tools/bop_gen.c from spinel bop_rows[]. Do not edit.\n"
        "   Include it after fx_tu.c, in the same TU. */\n"
        "#include \"fx_tu.h\"\n"
        "#define FX_BOX_INT(x) _Generic((x), sp_oint: sp_box_oint, default: sp_box_int)(x)\n"
        "#define FX_BOX_FLOAT(x) _Generic((x), sp_ofloat: sp_box_ofloat, default: sp_box_float)(x)\n"
        "/* A String argument ($s) of any kind: the TypeError of CRuby for a\n"
        "   value that is not a String, nil included. The compiler emits the\n"
        "   same check at a $s slot; a slot that takes nil is no row of the\n"
        "   table. */\n"
        "static const char *fx_bop_str(sp_RbVal v) {\n"
        "  return sp_poly_arg_str_chk(v);\n"
        "}\n",
        out);
  /* the TyKind numbers of the spinel checkout, for the argument kind masks */
  static const struct { const char *name; TyKind kind; } kinds[] = {
    { "NIL", TY_NIL }, { "INT", TY_INT }, { "FLOAT", TY_FLOAT }, { "STRING", TY_STRING },
    { "SYMBOL", TY_SYMBOL }, { "BOOL", TY_BOOL }, { "POLY", TY_POLY },
    { "INT_ARRAY", TY_INT_ARRAY }, { "FLOAT_ARRAY", TY_FLOAT_ARRAY },
    { "STR_ARRAY", TY_STR_ARRAY }, { "POLY_ARRAY", TY_POLY_ARRAY }, { "RANGE", TY_RANGE },
    { "FLOAT_RANGE", TY_FLOAT_RANGE }, { "STR_RANGE", TY_STR_RANGE },
    { "STR_INT_HASH", TY_STR_INT_HASH }, { "STR_STR_HASH", TY_STR_STR_HASH },
    { "INT_INT_HASH", TY_INT_INT_HASH }, { "INT_STR_HASH", TY_INT_STR_HASH },
    { "SYM_POLY_HASH", TY_SYM_POLY_HASH }, { "STR_POLY_HASH", TY_STR_POLY_HASH },
    { "POLY_POLY_HASH", TY_POLY_POLY_HASH }, { "REGEX", TY_REGEX }, { "MATCHDATA", TY_MATCHDATA },
    { "IO", TY_IO }, { "FIBER", TY_FIBER }, { "THREAD", TY_THREAD }, { "ENUMERATOR", TY_ENUMERATOR },
    { "QUEUE", TY_QUEUE }, { "MUTEX", TY_MUTEX }, { "CONDVAR", TY_CONDVAR },
    { "RATIONAL", TY_RATIONAL }, { "TIME", TY_TIME }, { "COMPLEX", TY_COMPLEX },
  };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++)
    fprintf(out, "#define FX_TY_%s %d\n", kinds[k].name, (int)kinds[k].kind);
  int id = 0;
  size_t nrows = sizeof bop_rows / sizeof bop_rows[0];
  for (size_t i = 0; i < nrows; i++) {
    const BuiltinOp *op = &bop_rows[i];
    if (op->emit != BOPE_TEMPLATE) {
      const char *rn = op->recv == BOP_ANY_ARRAY ? "ANY_ARRAY" : op->recv == BOP_ANY_HASH ? "ANY_HASH" :
                       (int)op->recv < 0 ? "family" : ty_name(op->recv);
      fprintf(man, "-1\t%zu\t%s\t%s\t-\t%s\temit %d\n", i, rn, op->name ? op->name : "",
              op->emit == BOPE_NONE ? "none" : "emitter", (int)op->emit);
      continue;
    }
    Variant vs[32];
    int nv = variants_of(op->recv, vs);
    if (nv == 0) {
      fprintf(man, "-1\t%zu\t%d\t%s\t-\tskip\treceiver family with no variants\n", i, (int)op->recv, op->name);
      continue;
    }
    for (int j = 0; j < nv; j++) {
      const Variant *v = &vs[j];
      const char *vname = ty_name(v->recv);
      const char *rname = (int)op->recv < 0 ? (op->recv == BOP_ANY_ARRAY ? "ANY_ARRAY" : "ANY_HASH") : vname;
      const TyTraits *rt = template_input(v->recv);
      Str body = { 0 }, boxed = { 0 }, recv = { 0 };
      g_temp = 0;
      g_arg_kinds[0] = op->arg0;
      g_arg_kinds[1] = op->arg1;
      int oint = 0;
      const char *why = NULL;
      if (!rt || !rt->ctype) why = "receiver kind with no C type";
      else if (!unbox(&recv, v->recv, "recv")) why = "receiver kind with no unbox";
      if (!why) why = expand(&body, op, v, &oint);
      if (!why && (op->flags & BOPF_RET_HANDLE) && result_kind(op, v) == TY_STRING) box_handle(&boxed, body.p);
      else if (!why) why = box(&boxed, result_kind(op, v), oint, body.p);
      if (why) {
        fprintf(man, "-1\t%zu\t%s\t%s\t%s\tskip\t%s\n", i, rname, op->name, vname, why);
      } else {
        fprintf(out, "\n/* row %zu: %s#%s (%s) */\n", i, rname, op->name, vname);
        fprintf(out, "#ifndef FX_BOP_OFF_%d\n", id);
        fprintf(out, "sp_RbVal fx_bop_%d(sp_RbVal recv, sp_RbVal *argv) {\n", id);
        fprintf(out, "  (void)argv;\n  %s r = %s;\n", rt->ctype, recv.p);
        /* a runtime function that parks the green thread runs without the
           walker lock, and its result is a root until the lock is back
           (fx_tu.c) */
        if (parks(body.p))
          fprintf(out, "  sp_RbVal res;\n  FX_UNLOCKED_ROOT(res = %s, SP_GC_ROOT_RBVAL(res));\n  return res;\n}\n#endif\n",
                  boxed.p);
        else fprintf(out, "  return %s;\n}\n#endif\n", boxed.p);
        fprintf(man, "%d\t%zu\t%s\t%s\t%s\tgen\t\n", id, i, rname, op->name, vname);
        if (id >= MAX_WRAPPERS) { fprintf(stderr, "bop_gen: more than %d wrappers\n", MAX_WRAPPERS); return 1; }
        wrappers[id] = (Wrapper){ rname, op->name, vname, op->argc_min, op->argc_max, g_arg_kinds[0], g_arg_kinds[1],
                                  op->feature };
        id++;
      }
      free(body.p); free(boxed.p); free(recv.p);
    }
  }
  /* arg0 / arg1: the kinds the first and second argument may have, one bit
     per TyKind (BOP_K), or 0 for any kind */
  /* feature: the library whose require gives the row (io/console), or NULL
     for a row of the core; the row answers after the require only */
  fputs("\ntypedef sp_RbVal (*fx_bop_fn)(sp_RbVal, sp_RbVal *);\n"
        "typedef struct { const char *recv, *name, *variant; int argc_min, argc_max;\n"
        "                 unsigned long long arg0, arg1; const char *feature; fx_bop_fn fn; } FxBop;\n",
        out);
  fprintf(out, "const int fx_bop_count = %d;\nconst FxBop fx_bop_table[] = {\n", id);
  for (int k = 0; k < id; k++) {
    const Wrapper *w = &wrappers[k];
    fprintf(out, "  { \"%s\", \"%s\", \"%s\", %d, %d, %#llxULL, %#llxULL, ",
            w->recv, w->name, w->variant, w->argc_min, w->argc_max, w->arg0, w->arg1);
    if (w->feature) fprintf(out, "\"%s\",\n", w->feature);
    else fputs("0,\n", out);
    fprintf(out, "#ifndef FX_BOP_OFF_%d\n    fx_bop_%d },\n#else\n    0 },\n#endif\n", k, k);
  }
  fputs("};\n", out);
  emit_arity_table(out);
  fclose(out);
  fclose(man);
  return 0;
}
