/* builtin_ops.c -- the builtin method rows (see builtin_ops.h). */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "builtin_ops.h"
#include "builtin_names.h"
#include "compiler.h"   /* sp_feature_enabled: a library row answers where the program has it */

/* The names a boxed builtin surface serves and the storage sites at which
   a String mutator is supported. Filter the rows before comparing names:
   each surface retains its previous comparison order and work count. */
static const struct {
  const char *name;
  unsigned readers, mutators;
} bop_name_traits[] = {
#include "builtin_name_traits.inc"
};

/* The rows of a name, in table order: the first through a table hashed on
   the first ask, the rest down a chain. The site index asks about each
   receiver, so a lookup should visit only the rows for the call's name. */
#define BOP_TRAIT_N ((int)(sizeof bop_name_traits / sizeof bop_name_traits[0]))
#define BOP_TRAIT_CAP 1024   /* a power of two above 4 * BOP_TRAIT_N */
static short bop_trait_head[BOP_TRAIT_CAP], bop_trait_next[BOP_TRAIT_N];
static int bop_trait_built;
static int bop_trait_first(const char *name) {
  if (!bop_trait_built) {
    for (int i = 0; i < BOP_TRAIT_CAP; i++) bop_trait_head[i] = -1;
    for (int i = BOP_TRAIT_N - 1; i >= 0; i--) {   /* reverse: chains run in table order */
      unsigned h = sp_strhash(bop_name_traits[i].name) & (BOP_TRAIT_CAP - 1);
      bop_trait_next[i] = -1;
      /* the bucket's chain holds one name: a row of another name probes on */
      while (bop_trait_head[h] >= 0 && !sp_streq(bop_name_traits[bop_trait_head[h]].name, bop_name_traits[i].name))
        h = (h + 1) & (BOP_TRAIT_CAP - 1);
      bop_trait_next[i] = bop_trait_head[h];
      bop_trait_head[h] = (short)i;
    }
    bop_trait_built = 1;
  }
  unsigned h = sp_strhash(name) & (BOP_TRAIT_CAP - 1);
  while (bop_trait_head[h] >= 0 && !sp_streq(bop_name_traits[bop_trait_head[h]].name, name))
    h = (h + 1) & (BOP_TRAIT_CAP - 1);
  return bop_trait_head[h];
}

int bop_name_has_reader(const char *name, unsigned surface) {
  if (!name) return 0;
  for (int i = bop_trait_first(name); i >= 0; i = bop_trait_next[i]) {
    if (!(bop_name_traits[i].readers & surface)) continue;
    return 1;
  }
  return 0;
}

int bop_name_mutates(const char *name, unsigned sites) {
  if (!name) return 0;
  for (int i = bop_trait_first(name); i >= 0; i = bop_trait_next[i]) {
    if (!bop_name_traits[i].mutators) continue;
    return (bop_name_traits[i].mutators & sites) == sites;
  }
  return 0;
}

/* The names a lone splat on a boxed receiver reaches through the generic
   entry (an_bi_generic_splat, bi_generic_fn), and the most arguments it
   takes them with (-1: every count it writes out). Each was run on every
   builtin receiver class that has it, and on those that lack it, with no,
   one, two and three arguments of each builtin kind (Integer, a Bignum,
   Float, String, Symbol, Regexp, Array, Hash, nil), and answered as CRuby
   does or raised, leaving the receiver and $~ as CRuby leaves them. A name
   some count of which answers otherwise stops below that count; a name the
   written-out call answers wrong for is left out (fill, utc, assoc ...), as
   is a name whose blockless form answers an Enumerator and any other name:
   their splat raises NoMethodError, as before. Sorted by name (strcmp). */
typedef struct { const char *name; int most; } BopGenericRow;
static const BopGenericRow bop_generic_rows[] = {
  { "abs", -1 }, { "abs2", -1 }, { "angle", -1 }, { "arg", -1 }, { "ascii_only?", -1 }, { "asctime", -1 },
  { "at", -1 }, { "b", -1 }, { "between?", -1 }, { "bit_length", -1 },
  { "byteindex", -1 }, { "byteoffset", -1 }, { "byterindex", -1 }, { "bytesize", -1 },
  { "byteslice", -1 }, { "capitalize", -1 }, { "capitalize!", -1 }, { "captures", -1 }, { "casecmp", -1 },
  { "casecmp?", -1 }, { "ceil", -1 }, { "center", -1 }, { "chars", -1 }, { "chomp", -1 }, { "chomp!", -1 },
  { "chop", -1 }, { "chop!", -1 }, { "chr", -1 }, { "clamp", -1 }, { "close", -1 }, { "closed?", -1 },
  { "codepoints", -1 }, { "coerce", -1 }, { "compact", -1 }, { "compare_by_identity?", -1 },
  { "concat", -1 }, { "conj", -1 }, { "conjugate", -1 }, { "ctime", -1 }, { "day", -1 },
  { "deconstruct_keys", -1 }, { "default", -1 }, { "delete!", -1 }, { "delete_at", -1 },
  { "delete_prefix", -1 }, { "delete_prefix!", -1 }, { "delete_suffix", -1 }, { "delete_suffix!", -1 },
  { "denominator", -1 }, { "difference", -1 }, { "div", -1 }, { "divmod", -1 }, { "downcase", -1 },
  { "downcase!", -1 }, { "drop", -1 }, { "dst?", -1 }, { "dump", -1 }, { "encode", -1 }, { "encoding", -1 },
  { "entries", -1 }, { "eof?", -1 }, { "exclude_end?", -1 }, { "fdiv", -1 }, { "finite?", -1 },
  { "flatten!", -1 }, { "floor", -1 }, { "friday?", -1 }, { "gcd", -1 }, { "getgm", -1 }, { "getlocal", -1 },
  { "getutc", -1 }, { "gmt?", -1 }, { "gmt_offset", -1 }, { "gmtoff", -1 }, { "has_value?", -1 },
  { "hex", -1 }, { "hour", -1 }, { "id2name", -1 }, { "imag", -1 }, { "imaginary", -1 },
  { "infinite?", -1 }, { "integer?", -1 }, { "intern", -1 }, { "intersection", -1 }, { "isdst", -1 },
  { "keys", -1 }, { "lcm", -1 }, { "ljust", -1 }, { "lstrip", -1 }, { "lstrip!", -1 }, { "magnitude", -1 },
  { "mday", -1 }, { "members", -1 }, { "merge", -1 }, { "merge!", -1 }, { "min", -1 }, { "modulo", -1 },
  { "mon", -1 }, { "monday?", -1 }, { "month", -1 }, { "nan?", -1 }, { "negative?", -1 }, { "next", -1 },
  { "next!", -1 }, { "next_float", -1 }, { "next_values", -1 }, { "nonzero?", -1 }, { "nsec", -1 },
  { "numerator", -1 }, { "oct", -1 }, { "offset", -1 }, { "ord", -1 }, { "pack", -1 }, { "peek", -1 },
  { "peek_values", -1 }, { "phase", -1 }, { "polar", -1 }, { "pop", -1 }, { "positive?", -1 },
  { "post_match", -1 }, { "pre_match", -1 }, { "prepend", -1 }, { "prev_float", -1 }, { "read", -1 },
  { "real", -1 }, { "real?", -1 }, { "rect", -1 }, { "rectangular", -1 }, { "regexp", -1 },
  { "replace", -1 }, { "reverse", -1 }, { "reverse!", -1 }, { "rjust", -1 }, { "rotate!", -1 },
  { "round", -1 }, { "rpartition", -1 }, { "rstrip", -1 }, { "rstrip!", -1 }, { "saturday?", -1 }, { "scan", -1 }, { "scrub", -1 },
  { "scrub!", -1 }, { "sec", -1 }, { "shift", -1 }, { "sort", -1 }, { "sort!", -1 }, { "split", -1 },
  { "squeeze", -1 }, { "squeeze!", -1 }, { "store", -1 }, { "strip", -1 }, { "strip!", -1 }, { "sub", -1 },
  { "sub!", -1 }, { "subsec", -1 }, { "succ", -1 }, { "succ!", -1 }, { "sum", -1 }, { "sunday?", -1 },
  { "swapcase", -1 }, { "swapcase!", -1 }, { "sync", -1 }, { "take", -1 }, { "thursday?", -1 },
  { "to_ary", -1 }, { "to_f", -1 }, { "to_hash", -1 }, { "to_str", -1 }, { "to_sym", -1 }, { "tr", -1 },
  { "tr_s", -1 }, { "tr_s!", -1 }, { "truncate", -1 }, { "tuesday?", -1 }, { "tv_nsec", -1 },
  { "tv_sec", -1 }, { "tv_usec", -1 }, { "union", -1 }, { "uniq", -1 }, { "uniq!", -1 }, { "unpack", -1 },
  { "unpack1", -1 }, { "upcase", -1 }, { "upcase!", -1 }, { "update", -1 }, { "usec", -1 }, { "utc?", -1 },
  { "utc_offset", -1 }, { "valid_encoding?", -1 }, { "value?", -1 }, { "values", -1 }, { "wday", -1 },
  { "wednesday?", -1 }, { "yday", -1 }, { "year", -1 }, { "zero?", -1 }, { "zone", -1 }
};

static int bop_generic_cmp(const void *k, const void *r) {
  return strcmp((const char *)k, *(const char *const *)r);
}

int bop_generic_entry(const char *name, int *most) {
  if (!name) return 0;
  const BopGenericRow *r = bsearch(name, bop_generic_rows, sizeof bop_generic_rows / sizeof bop_generic_rows[0],
            sizeof bop_generic_rows[0], bop_generic_cmp);
  if (r && most) *most = r->most;
  return r != NULL;
}

/* What a builtin calls back on the values it is handed: the callbacks of each
   (builtin, receiver) row, the rows, and the roles by callback name, all
   generated from a CRuby run (tools/gen_builtin_callbacks.rb). The receiver
   "*" of a builtin is its union over receivers, or -1 callbacks for a core
   name no receiver was probed for. Rows are sorted by builtin, then receiver
   ("*" first), and each row's callbacks by name; builtin_ops_callbacks_check
   holds the file to that. */
static const BopCallback bop_cb_pairs[] = {
#define BCB_PART 1
#include "builtin_callbacks.inc"
#undef BCB_PART
};

typedef struct { const char *builtin, *recv; int first, count; } BopCbRow;
static const BopCbRow bop_cb_rows[] = {
#define BCB_PART 2
#include "builtin_callbacks.inc"
#undef BCB_PART
};

static const BopCallback bop_cb_roles[] = {
#define BCB_PART 3
#include "builtin_callbacks.inc"
#undef BCB_PART
};

#define BOP_CB_ROWS ((int)(sizeof bop_cb_rows / sizeof bop_cb_rows[0]))
#define BOP_CB_PAIRS ((int)(sizeof bop_cb_pairs / sizeof bop_cb_pairs[0]))
#define BOP_CB_ROLES ((int)(sizeof bop_cb_roles / sizeof bop_cb_roles[0]))

static const BopCbRow *bop_cb_find(const char *builtin, const char *recv) {
  int lo = 0, hi = BOP_CB_ROWS - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const BopCbRow *r = &bop_cb_rows[mid];
    int c = strcmp(builtin, r->builtin);
    if (!c) c = strcmp(recv, r->recv);
    if (!c) return r;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return NULL;
}

int bop_core_name(const char *name) {
  return name && bop_cb_find(name, "*") != NULL && !builtin_name_unloaded(name);
}

int bop_name_callbacks(const char *builtin, const BopCallback **out) {
  if (out) *out = NULL;
  const BopCbRow *r = builtin ? bop_cb_find(builtin, "*") : NULL;
  if (!r) return 0;
  if (r->count < 0) return -1;
  if (out) *out = bop_cb_pairs + r->first;
  return r->count;
}

int bop_callback_names(const BopCallback **out) {
  if (out) *out = bop_cb_roles;
  return BOP_CB_ROLES;
}

unsigned bop_callback_roles(const char *name) {
  int lo = 0, hi = BOP_CB_ROLES - 1;
  while (name && lo <= hi) {
    int mid = (lo + hi) / 2, c = strcmp(name, bop_cb_roles[mid].name);
    if (!c) return bop_cb_roles[mid].roles;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return 0;
}

int bop_class_callbacks(const char *recv_class, const char *builtin, const BopCallback **out) {
  if (out) *out = NULL;
  const BopCbRow *r = recv_class && builtin ? bop_cb_find(builtin, recv_class) : NULL;
  if (!r) return -1;
  if (out) *out = bop_cb_pairs + r->first;
  return r->count;
}

/* --check-bop-features: a row of a method CRuby has only with a library (Socket::Option#data, IO#winsize) names that
   library as its feature, or the name reads as answered by a builtin in every program, and a program's own method
   of the name loses the facts a builtin could answer for (CRuby's method tables, builtin_method_lib_ok) */
static const char *bop_kind_class(TyKind t) {
  if (ty_is_array(t)) return "Array";
  if (ty_is_hash(t)) return "Hash";
  if (ty_is_string(t)) return "String";
  switch (t) {
    case TY_INT: return "Integer";
    case TY_FLOAT: return "Float";
    case TY_SYMBOL: return "Symbol";
    case TY_NIL: return "NilClass";
    case TY_BOOL: return "TrueClass";
    case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_TIME_RANGE: case TY_OBJ_RANGE: return "Range";
    case TY_PROC: return "Proc";
    case TY_TIME: return "Time";
    case TY_REGEX: return "Regexp";
    case TY_MATCHDATA: return "MatchData";
    case TY_COMPLEX: return "Complex";
    case TY_RATIONAL: return "Rational";
    case TY_ENUMERATOR: return "Enumerator";
    case TY_EXCEPTION: return "Exception";
    case TY_CLASS: return "Class";
    case TY_METHOD: return "Method";
    case TY_IO: return "IO";
    case TY_DIR: return "Dir";
    case TY_FIBER: return "Fiber";
    case TY_THREAD: return "Thread";
    case TY_MUTEX: return "Thread::Mutex";
    case TY_QUEUE: return "Thread::Queue";
    case TY_CONDVAR: return "Thread::ConditionVariable";
    case TY_RANDOM: return "Random";
    case TY_PROCESS_STATUS: return "Process::Status";
    case TY_TMS: return "Process::Tms";
    case TY_ADDRINFO: return "Addrinfo";
    case TY_SOCKOPT: return "Socket::Option";
    case TY_OPENSTRUCT: return "OpenStruct";
    default: return NULL;
  }
}
int builtin_ops_features_check(void) {
  int bad = 0;
  for (int i = 0; i < bop_row_count(); i++) {
    const BuiltinOp *r = bop_row(i);
    const char *cls = r && r->name ? bop_kind_class(r->recv) : NULL;
    if (!cls || builtin_method_lib_ok(cls, r->name, r->feature)) continue;
    fprintf(stderr, "check-bop-features: %s#%s: CRuby has it only with a library, and the row's feature is %s\n", cls, r->name,
            r->feature ? r->feature : "none");
    bad = 1;
  }
  return bad;
}

/* --check-bop-callbacks: the generated tables hold the shape the lookups
   assume. Rows are in strict (builtin, receiver) order; each builtin's first
   row is its "*" union and no other row is; a row's callbacks are a run of the
   pair table, a run that is new starts where the last one ended and one
   already emitted lies before that point (identical runs are shared), the
   runs cover the table, each strictly sorted by name with known roles; the union row is exactly the union of its builtin's other rows (or
   -1 with no other row); the roles by name are the union over the "*" rows;
   and the three names asked through rb_check_funcall carry BCR_ASKED and
   nothing else. */
/* the roles `name` has in the rows [from, to) */
static unsigned bop_cb_rows_roles(int from, int to, const char *name) {
  unsigned roles = 0;
  for (int i = from; i < to; i++) {
    const BopCbRow *r = &bop_cb_rows[i];
    for (int k = 0; k < r->count; k++)
      if (sp_streq(bop_cb_pairs[r->first + k].name, name)) roles |= bop_cb_pairs[r->first + k].roles;
  }
  return roles;
}

static int bop_cb_check_row(const BopCbRow *r) {
  int bad = 0;
  for (int k = 0; k < r->count; k++) {
    const BopCallback *c = &bop_cb_pairs[r->first + k];
    if (!c->roles || (c->roles & ~BCR_ALL)) {
      fprintf(stderr, "check-bop-callbacks: %s %s: %s has roles %u\n", r->builtin, r->recv, c->name, c->roles);
      bad++;
    }
    if (is_check_funcall_name(c->name) ? c->roles != BCR_ASKED : (c->roles & BCR_ASKED) != 0) {
      fprintf(stderr, "check-bop-callbacks: %s %s: %s has roles %u; BCR_ASKED is for respond_to?, respond_to_missing? and method_missing alone\n",
              r->builtin, r->recv, c->name, c->roles);
      bad++;
    }
    if (k && strcmp(bop_cb_pairs[r->first + k - 1].name, c->name) >= 0) {
      fprintf(stderr, "check-bop-callbacks: %s %s: callbacks not sorted at %s\n", r->builtin, r->recv, c->name);
      bad++;
    }
  }
  return bad;
}

/* the "*" row at i against the other rows of its builtin, which end at `end` */
static int bop_cb_check_union(int i, int end) {
  const BopCbRow *star = &bop_cb_rows[i];
  int bad = 0;
  for (int k = 0; k < star->count; k++) {
    const BopCallback *c = &bop_cb_pairs[star->first + k];
    if (bop_cb_rows_roles(i + 1, end, c->name) != c->roles) {
      fprintf(stderr, "check-bop-callbacks: %s: the \"*\" row's %s (roles %u) is not the union of the receivers'\n",
              star->builtin, c->name, c->roles);
      bad++;
    }
  }
  for (int j = i + 1; j < end; j++)
    for (int k = 0; k < bop_cb_rows[j].count; k++) {
      const char *name = bop_cb_pairs[bop_cb_rows[j].first + k].name;
      if (!bop_cb_rows_roles(i, i + 1, name)) {
        fprintf(stderr, "check-bop-callbacks: %s %s: %s is not in the \"*\" row\n", star->builtin, bop_cb_rows[j].recv, name);
        bad++;
      }
    }
  return bad;
}

int builtin_ops_callbacks_check(void) {
  int bad = 0, next = 0, builtins = 0;
  for (int i = 0; i < BOP_CB_ROWS; i++) {
    const BopCbRow *r = &bop_cb_rows[i];
    int star = sp_streq(r->recv, "*");
    int new_builtin = i == 0 || !sp_streq(bop_cb_rows[i - 1].builtin, r->builtin);
    int end = i + 1;
    while (end < BOP_CB_ROWS && sp_streq(bop_cb_rows[end].builtin, r->builtin)) end++;
    if (i && strcmp(bop_cb_rows[i - 1].builtin, r->builtin) > 0) {
      fprintf(stderr, "check-bop-callbacks: rows not sorted at %s\n", r->builtin);
      bad++;
    }
    else if (!new_builtin && strcmp(bop_cb_rows[i - 1].recv, r->recv) >= 0) {
      fprintf(stderr, "check-bop-callbacks: %s: receivers not sorted at %s\n", r->builtin, r->recv);
      bad++;
    }
    if (star != new_builtin) {
      fprintf(stderr, "check-bop-callbacks: %s %s: the \"*\" row is each builtin's first and only one\n", r->builtin, r->recv);
      bad++;
    }
    if (r->count < 0) {
      if (!star || end != i + 1) {
        fprintf(stderr, "check-bop-callbacks: %s %s: -1 callbacks belongs to a \"*\" row alone\n", r->builtin, r->recv);
        bad++;
      }
      builtins += new_builtin;
      continue;
    }
    if (r->first < 0 || r->first + r->count > (r->first == next ? BOP_CB_PAIRS : next)) {
      fprintf(stderr, "check-bop-callbacks: %s %s: callbacks %d+%d are neither a new run nor one emitted before\n", r->builtin, r->recv, r->first, r->count);
      bad++;
      continue;
    }
    if (r->first == next) next += r->count;
    builtins += new_builtin;
    bad += bop_cb_check_row(r);
    if (star) bad += bop_cb_check_union(i, end);
  }
  if (next != BOP_CB_PAIRS) {
    fprintf(stderr, "check-bop-callbacks: %d callbacks are in no row\n", BOP_CB_PAIRS - next);
    bad++;
  }
  for (int i = 0; i < BOP_CB_ROLES; i++) {
    const BopCallback *c = &bop_cb_roles[i];
    unsigned want = 0;
    for (int j = 0; j < BOP_CB_ROWS; j++)
      if (sp_streq(bop_cb_rows[j].recv, "*")) want |= bop_cb_rows_roles(j, j + 1, c->name);
    if (want != c->roles) {
      fprintf(stderr, "check-bop-callbacks: the roles of %s are %u, the rows' union %u\n", c->name, c->roles, want);
      bad++;
    }
    if (i && strcmp(bop_cb_roles[i - 1].name, c->name) >= 0) {
      fprintf(stderr, "check-bop-callbacks: roles not sorted at %s\n", c->name);
      bad++;
    }
  }
  fprintf(stderr, "check-bop-callbacks: %d builtins, %d rows, %d callbacks, %d callback names, %d problems\n",
          builtins, BOP_CB_ROWS, BOP_CB_PAIRS, BOP_CB_ROLES, bad);
  return bad;
}

static const BuiltinZeroOp bop_zero_ops[] = {
#define BZ_IO(name, fn, ret, max, mode, poly_ret, tail, fl) \
  { TY_IO, name, #fn, poly_ret, tail },
#define BZ_STR(name, fn, ret, max, block) \
  { TY_STRING, name, #fn, ret, "" },
#include "builtin_zero_ops.inc"
#undef BZ_IO
#undef BZ_STR
};

#define BOP_NZERO ((int)(sizeof bop_zero_ops / sizeof bop_zero_ops[0]))
#define BOP_ZERO_CAP 128
_Static_assert(BOP_NZERO * 2 <= BOP_ZERO_CAP, "bop_zero_ht load factor <= 50%");
static unsigned char bop_zero_ht[BOP_ZERO_CAP];
static int bop_zero_built;

const BuiltinZeroOp *bop_zero_find(TyKind recv, const char *name) {
  if (!name) return NULL;
  if (!bop_zero_built) {
    for (int i = 0; i < BOP_NZERO; i++) {
      unsigned h = (((unsigned)bop_zero_ops[i].recv * 2654435761u) ^ sp_strhash(bop_zero_ops[i].name)) & (BOP_ZERO_CAP - 1);
      while (bop_zero_ht[h]) h = (h + 1) & (BOP_ZERO_CAP - 1);
      bop_zero_ht[h] = (unsigned char)(i + 1);
    }
    bop_zero_built = 1;
  }
  unsigned h = (((unsigned)recv * 2654435761u) ^ sp_strhash(name)) & (BOP_ZERO_CAP - 1);
  for (unsigned slot; (slot = bop_zero_ht[h]) != 0; h = (h + 1) & (BOP_ZERO_CAP - 1)) {
    const BuiltinZeroOp *r = &bop_zero_ops[slot - 1];
    if (r->recv == recv && sp_streq(r->name, name)) return r;
  }
  return NULL;
}

#define BZ_EMIT_DIRECT BOPE_TEMPLATE
#define BZ_EMIT_CLOSE BOPE_TEMPLATE
#define BZ_EMIT_SELF BOPE_TEMPLATE
#define BZ_EMIT_NONE BOPE_NONE
#define BZ_ARG_DIRECT(fn) #fn "($r)"
#define BZ_ARG_CLOSE(fn) "({ " #fn "($r); sp_box_nil(); })"
#define BZ_ARG_SELF(fn) "({ sp_File *_t$t = $r; " #fn "(_t$t); _t$t; })"
#define BZ_ARG_NONE(fn) NULL
#define BZ_IO(name, fn, ret, max, mode, poly_ret, tail, fl) \
  { TY_IO, name, 0, max, BF_ANY, ret, BZ_EMIT_##mode, BZ_ARG_##mode(fn), 0, 0, fl },
#define BZ_STR(name, fn, ret, max, block) \
  { TY_STRING, name, 0, max, block, ret, BOPE_TEMPLATE, #fn "($r)", 0 },

/* Rows grouped by receiver kind. Within a kind the order does not matter:
   lookups go through the sorted index below. */
static const BuiltinOp bop_rows[] = {
  /* receiverless builtins (BOP_KERNEL): a call with no receiver that cplan_kernel_row hands to its row; the result is the row's, the text is over the arguments. BOPF_INTERNAL: the compiler's own calls, which the program neither writes nor shadows. */
  { BOP_KERNEL, "__enum_resume_collect", 2, 2, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "sp_enum_resume_collect($b0, $s1)", 0, 0, BOPF_INTERNAL },
  /* (an Array operation's operand converted through its #to_ary at run time: the Array, else CRuby's TypeError; and
     for <=>, that object boxed, which the call converts itself, once: desugar_array_op_to_ary) */
  /* what a splat of the value gathers: its to_a's elements, or the value alone (desugar_splat_to_a) */
  { BOP_KERNEL, "__splat_items", 1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "sp_poly_to_poly_array(sp_splat_to_array($b0))", 0, 0, BOPF_INTERNAL },
  /* the Array itself that a splat converts the value to, its elements not read yet (split_kwsplat_calls, fwd_splat_converts) */
  { BOP_KERNEL, "__splat_list", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "sp_splat_to_array($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__ary_operand", 1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "sp_poly_set_operand($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__ary_operand_boxed", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "$b0", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__enum_sum_start", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "sp_enum_sum_start($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__enum_sum_step", 2, 2, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "sp_enum_sum_step($b0, $b1)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__enum_pair_chk", 1, 1, BF_NONE, TY_VOID, BOPE_TEMPLATE,
    "sp_to_h_pair_chk($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__enum_sum_result", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "sp_enum_sum_result($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__int_range_p", 1, 1, BF_NONE, TY_BOOL, BOPE_TEMPLATE,
    "({ sp_RbVal _irv = $b0; _irv.tag == SP_TAG_OBJ && _irv.cls_id == SP_BUILTIN_RANGE && _irv.v.p; })", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__range_of", 1, 1, BF_NONE, TY_RANGE, BOPE_TEMPLATE,
    "sp_poly_range_recv($b0, \"each\")", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__range_sum_walk", 1, 1, BF_NONE, TY_BOOL, BOPE_TEMPLATE,
    "sp_range_sum_walk($e0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__range_min_count", 2, 2, BF_NONE, TY_INT, BOPE_TEMPLATE,
    "({ sp_range_min_check($e0); sp_range_first_count($i1); })", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__range_first_count", 2, 2, BF_NONE, TY_INT, BOPE_TEMPLATE,
    "({ sp_range_first_check_any($e0); sp_range_first_count($i1); })", 0, 0, BOPF_INTERNAL },
  /* (a define_method block's keywords, bound from its **rest: dm_block_keywords_to_rest) */
  { BOP_KERNEL, "__kw_verify", 4, 4, BF_NONE, TY_VOID, BOPE_TEMPLATE,
    "sp_kwargs_verify_names($b0, $s1, $s2, $i3)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__singleton_alias_missing", 3, 3, BF_NONE, TY_VOID, BOPE_TEMPLATE,
    "sp_raise_singleton_alias_absent($i0, $s1, $s2)", 0, 0, BOPF_INTERNAL | BOPF_DIVERGES },
  { BOP_KERNEL, "__remove_missing", 5, 5, BF_NONE, TY_VOID, BOPE_TEMPLATE,
    "sp_raise_remove_absent($i0, $i1, $s2, $s3, !$i4)", 0, 0, BOPF_INTERNAL | BOPF_DIVERGES },
  { BOP_KERNEL, "__undef_missing", 4, 4, BF_NONE, TY_VOID, BOPE_TEMPLATE,
    "sp_raise_undef_absent($b0, $s1, $s2, $s3)", 0, 0, BOPF_INTERNAL | BOPF_DIVERGES },
  /* (a visibility word's name that is no method where it runs: NameError#name is the Symbol) */
  { BOP_KERNEL, "__word_missing", 4, 4, BF_NONE, TY_VOID, BOPE_TEMPLATE,
    "sp_raise_lookup_absent($b0, $s1, 0, $s2, $s3)", 0, 0, BOPF_INTERNAL | BOPF_DIVERGES },
  /* (the receiver a respond_to? of a reopened guard class's method asks, nil for a value of that class until the
     reopening's mark is set: desugar_builtin_reopen_methods) */
  { BOP_KERNEL, "__reopen_ahead", 3, 3, BF_NONE, TY_POLY, BOPE_TEMPLATE,
    "sp_reopen_ahead($b0, $s1, $b2)", 0, 0, BOPF_INTERNAL },
  /* (the reopening's mark where Object's method tests it: a plain read of the Boolean, the branch likely) */
  { BOP_KERNEL, "__reopen_ran", 1, 1, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "SP_LIKELY(sp_poly_truthy($b0))", 0, 0, BOPF_INTERNAL },
  /* (a feature hook's super where the hook may have written its parameter: the value is still the one given,
     else NotImplementedError or TypeError, lr_feat_supers) */
  { BOP_KERNEL, "__feat_base_same", 3, 3, BF_NONE, TY_BOOL, BOPE_TEMPLATE,
    "sp_feat_base_same($b0, $b1, $s2)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__env_to_h",  0, 0, BF_NONE, TY_STR_STR_HASH, BOPE_TEMPLATE, "sp_env_to_h()", 0, 0, BOPF_INTERNAL },  /* the desugared ENV snapshot (#2742) */
  /* (one representation: a String Hash holds the String it is handed, and ENV a frozen copy; ENV itself as a value is a snapshot that copies what is stored into it) */
  { BOP_KERNEL, "__env_value", 0, 0, BF_NONE, TY_STR_STR_HASH, BOPE_TEMPLATE, "sp_env_value()", 0, 0, BOPF_INTERNAL },
  /* the mark of a Hash or an Array extended with a module (analyze_core_extend.c) */
  { BOP_KERNEL, "__core_extend", 2, 2, BF_NONE, TY_VOID, BOPE_TEMPLATE, "sp_core_extend($b0, $i1)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__core_extended", 2, 2, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "sp_core_extended($b0, $i1)", 0, 0, BOPF_INTERNAL },
  /* is the value an OpenStruct with a member of the Symbol's name (desugar_ostruct_member_shadow) */
  { BOP_KERNEL, "__ostruct_member_p", 2, 2, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "sp_ostruct_member_p($b0, $b1)", 0, 0, BOPF_INTERNAL },
  /* the member table an OpenStruct's each_pair and to_h { } walk (desugar_ostruct_walk): of a typed receiver, of a boxed one (any other value itself), and the label of a boxed blockless each_pair */
  { BOP_KERNEL, "__ostruct_table", 2, 2, BF_NONE, TY_SYM_POLY_HASH, BOPE_TEMPLATE, "sp_ostruct_table($b0, $b1)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__ostruct_walked", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_ostruct_walked($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__ostruct_pair_enum", 2, 2, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_ostruct_pair_enum($b0, $b1)", 0, 0, BOPF_INTERNAL },
  /* the implicit conversions of a call's operands, run ahead of the call (split_kwsplat_calls): a `**` operand's to_hash, a `&` operand's whole conversion (a kind that is already what the call converts stays what it is, typed; any other is converted at run time) */
  { BOP_KERNEL, "__reduce_operator", 1, 1, BF_NONE, TY_SYMBOL, BOPE_TEMPLATE,
    "sp_poly_inject_op($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__kw_hash",   1, 1, BF_NONE, TY_POLY, BOPE_CONV_USER_OK, "sp_kw_splat_conv", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__blk_conv",  1, 1, BF_NONE, BOPR_ARG0, BOPE_TEMPLATE, "$e0",
    BOP_K(TY_NIL) | BOP_K(TY_SYMBOL) | BOP_K(TY_PROC) | BOP_K(TY_CURRY) | BOP_K(TY_METHOD) |
    BOP_K(TY_STR_INT_HASH) | BOP_K(TY_STR_STR_HASH) | BOP_K(TY_INT_INT_HASH) | BOP_K(TY_INT_STR_HASH) |
    BOP_K(TY_SYM_POLY_HASH) | BOP_K(TY_STR_POLY_HASH) | BOP_K(TY_POLY_POLY_HASH), 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__blk_conv",  1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_poly_blk_conv($b0)", 0, 0, BOPF_INTERNAL },
  /* (p's text for an object of the program's in $stdout: desugar_std_stream_bare_output) */
  { BOP_KERNEL, "__p_line_to", 2, 2, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "sp_poly_p_line_to($b0, $b1)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__text_to",   2, 2, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "sp_poly_text_to($b0, $b1)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__mm_recv_desc", 1, 1, BF_NONE, TY_STRING, BOPE_TEMPLATE, "sp_nomethod_recv_desc($b0)", 0, 0, BOPF_INTERNAL },
  /* (an object with a singleton class, as a NoMethodError names it: `#<K:0x...>`) */
  { BOP_KERNEL, "__mm_obj_desc", 1, 1, BF_NONE, TY_STRING, BOPE_TEMPLATE, "sp_obj_to_s_fallback($b0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__to_s_or_desc", 2, 2, BF_NONE, TY_STRING, BOPE_TEMPLATE, "sp_to_s_or_desc($b0, $b1)", 0, 0, BOPF_INTERNAL },
  /* the reason a call of a method_missing for a call that found no method sets and BasicObject#method_missing's error
     reads (sp_exc_mm_why: desugar_method_missing_why, mms_rewrite), the 4 bit its pending mark: a call sets the reason
     with the mark, and a hook takes it at its start (__mm_why_enter) or, unmarked, the reason of a call that found
     none; a super into another hook marks the current one again (__mm_why_keep) */
  { BOP_KERNEL, "__mm_why_set", 1, 1, BF_NONE, TY_NIL, BOPE_TEMPLATE, "(sp_exc_mm_why = (int)($i0) | 4, 0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__mm_why_enter", 0, 0, BF_NONE, TY_NIL, BOPE_TEMPLATE, "(sp_exc_mm_why = (sp_exc_mm_why & 4) ? (sp_exc_mm_why & 3) : 0, 0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__mm_why_keep", 0, 0, BF_NONE, TY_NIL, BOPE_TEMPLATE, "(sp_exc_mm_why |= 4, 0)", 0, 0, BOPF_INTERNAL },
  /* (a super's mark, 8 beside the 4: an undefined hook it reaches tells the super, and any other takes the reason) */
  { BOP_KERNEL, "__mm_why_super", 0, 0, BF_NONE, TY_NIL, BOPE_TEMPLATE, "(sp_exc_mm_why |= 12, 0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__mm_why_undef", 0, 0, BF_NONE, TY_NIL, BOPE_TEMPLATE, "(sp_exc_mm_why = (sp_exc_mm_why & 12) == 12 ? 6 : sp_exc_mm_why, 0)", 0, 0, BOPF_INTERNAL },
  /* the one evaluation of a held Struct's keyword_init maker (desugar_class_value_record_builders) */
  { BOP_KERNEL, "__cvr_once", 1, 1, BF_NONE, TY_NIL, BOPE_TEMPLATE, "(sp_class_site_once($i0), 0)", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "__mm_why",     0, 0, BF_NONE, TY_INT, BOPE_TEMPLATE, "((sp_int)(sp_exc_mm_why & 3))", 0, 0, BOPF_INTERNAL },
  { BOP_KERNEL, "String", 1, 1, BF_ANY, TY_STRING, BOPE_KERNEL_STRING, NULL, 0, 0, BOPF_RET_HANDLE },
  /* Kernel#respond_to_missing?: false, its two operands, where they have an effect, run first (private: a program's own definition, and the explicit forms that reach it, are the plan's) */
  { BOP_KERNEL, "respond_to_missing?", 2, 2, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "($j0$j1(sp_bool)0)" },
#include "builtin_zero_ops.inc"
  /* Stage 1 is the boxed display fallback after ordinary dispatch. Only
     id2name guarantees a String handle where it returns. */
  { BOP_BOXED_FALLBACK, "to_s", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_poly_to_s_box($r)", 0, 0, 0, 1 },
  { BOP_BOXED_FALLBACK, "inspect", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_poly_inspect_box($r)", 0, 0, 0, 1 },
  { BOP_BOXED_FALLBACK, "id2name", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_poly_sym_id2name($r)", 0, 0, BOPF_RET_HANDLE, 1 },
  { BOP_BOXED_FALLBACK, "append_as_bytes", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_STRING_APPEND_AS_BYTES, NULL, 0, 0, BOPF_SELF | BOPF_ARGV },
  /* Boxed reads that answer a new Array. A zero-argument rotate uses one;
     shuffle has no count. Reached after the earlier routes: a call inference
     types by a rule of its own (a builtin's super from its reopening, the
     builtin-only re-derivation) records no row (BOPF_INFERRED) */
  { BOP_BOXED_FALLBACK, "take",    1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_COUNT, "sp_poly_arr_take_n", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "first",   1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_COUNT, "sp_poly_arr_take", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "last",    1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_OR_RANGE, "sp_poly_arr_last_n", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "drop",    1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_COUNT, "sp_poly_arr_drop", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "rotate",  0, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_ONLY,  "sp_poly_arr_rotate", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "min",     1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_COUNT, "sp_poly_arr_min_n", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "max",     1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_COUNT, "sp_poly_arr_max_n", 0, 0, BOPF_INFERRED },
  { BOP_BOXED_FALLBACK, "shuffle", 0, 0, BF_NONE, TY_POLY_ARRAY, BOPE_BOXED_ARRAY_ONLY,  "sp_poly_arr_shuffle", 0, 0, BOPF_INFERRED },

  { TY_POLY, "upcase", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "sp_poly_case_conv($r, sp_str_upcase, \"upcase\")", 0, 0, 0, 1 },
  { TY_POLY, "downcase", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "sp_poly_case_conv($r, sp_str_downcase, \"downcase\")", 0, 0, 0, 1 },
  { TY_POLY, "capitalize", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "sp_poly_case_conv($r, sp_str_capitalize, \"capitalize\")", 0, 0, 0, 1 },
  { TY_POLY, "swapcase", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "sp_poly_case_conv($r, sp_str_swapcase, \"swapcase\")", 0, 0, 0, 1 },
  /* Boxed String transforms; stage 1 retains the zero-argument dispatch position.
     No builtin but String answers dump, b, scrub, encode, strip, lstrip,
     rstrip, chomp, chop or to_str, and the receiver is
     read as a String (NoMethodError for any other value), so each answers a
     String; a program class's own method of the name widens the call
     (an_poly_concrete). */
  { TY_POLY, "dump", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_dump(sp_poly_recv_s($r, \"dump\"))", 0, 0, 0, 1 },
  { TY_POLY, "b", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_String_binary_copy(sp_poly_recv_s($r, \"b\"))", 0, 0, BOPF_RET_HANDLE, 1 },   /* a binary copy (#4441) */
  { TY_POLY, "scrub", 0, 1, BF_REQUIRED, TY_STRING, BOPE_STRING_SCRUB_BLOCK, NULL, 0, 0, BOPF_WALKS_RECV, 1 },
  { TY_POLY, "scrub", 0, 0, BF_NONE, TY_STRING, BOPE_TEMPLATE,
    "sp_str_scrub(sp_poly_recv_s($r, \"scrub\"), 0)", 0, 0, 0, 1 },
  { TY_POLY, "encode", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_encode_dflt(sp_poly_recv_s($r, \"encode\"))", 0, 0, 0, 1 },
  { TY_POLY, "strip", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_strip(sp_poly_recv_s($r, \"strip\"))", 0, 0, 0, 1 },
  { TY_POLY, "lstrip", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_lstrip(sp_poly_recv_s($r, \"lstrip\"))", 0, 0, 0, 1 },
  { TY_POLY, "rstrip", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_rstrip(sp_poly_recv_s($r, \"rstrip\"))", 0, 0, 0, 1 },
  { TY_POLY, "chomp", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_chomp(sp_poly_recv_s($r, \"chomp\"))", 0, 0, 0, 1 },
  { TY_POLY, "chop", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_str_chop(sp_poly_recv_s($r, \"chop\"))", 0, 0, 0, 1 },
  { TY_POLY, "to_str", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE,
    "sp_poly_recv_s($r, \"to_str\")", 0, 0, 0, 1 },   /* the String itself */
  { TY_POLY, "undump", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "sp_box_str_new(sp_str_undump(sp_poly_recv_s($r, \"undump\")))", 0, 0, 0, 1 },
  /* The case mappings given options. They leave a block unused, as the rows
     with none above do, so `x.downcase(:ascii) { }` maps and checks its
     options as it would without one: a row that refused the block left the
     call to the dispatch, which raised NoMethodError naming String or Symbol. */
  { TY_POLY, "upcase", 1, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_POLY_CASE_OPTIONS, "0" },
  { TY_POLY, "downcase", 1, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_POLY_CASE_OPTIONS, "1" },
  { TY_POLY, "capitalize", 1, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_POLY_CASE_OPTIONS, "0" },
  { TY_POLY, "swapcase", 1, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_POLY_CASE_OPTIONS, "0" },

  /* Random's scalar readers and byte string, also used by its poly face. */
  { TY_RANDOM, "rand", 0, 0, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "sp_Random_rand_float($r)", 0, 0, 0 },
  { TY_RANDOM, "seed", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "sp_Random_seed($r)", 0, 0, 0 },
  /* the private state: the generator's word, as a non-negative Integer (PCG's, not CRuby's Mersenne Twister's: two
     generators that will draw the same answer the same) */
  { TY_RANDOM, "state", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "((sp_int)(($r)->state >> 1))", 0, 0, 0 },
  { TY_RANDOM, "bytes", 1, 1, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_Random_bytes($r, $i0)", BOP_K(TY_INT), 0, 0 },
  { TY_RANDOM, "bytes", 1, 1, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_Random_bytes($h, sp_random_bytes_count($b0))", 0, 0, 0 },
  /* a positive Integer literal or no argument is rand (desugar_random_number_calls);
     any other argument decides its answer's kind at run time */
  { TY_RANDOM, "random_number", 1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_random_number($h, $b0)", 0, 0, 0 },
  /* Preserve the result of the legacy inference for invalid counts too;
     emission's arity guard raises before an operation is selected. */
  { TY_RANDOM, "seed", 0, BOP_ARGC_ANY, BF_ANY, TY_INT, BOPE_NONE, NULL, 0, 0, 0 },
  { TY_RANDOM, "bytes", 0, BOP_ARGC_ANY, BF_ANY, TY_STRING, BOPE_NONE, NULL, 0, 0, 0 },

  /* Class-gated exception accessors, used behind the Object fallback. */
  { TY_EXCEPTION, "key", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_key_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "receiver", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_receiver_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "matchee", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_matchee_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "args", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_args_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "private_call?", 0, 0, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "sp_exc_private_call_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "reason", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_reason_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "exit_value", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_exit_value_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "tag", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_tag_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "value", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_throw_value_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "status", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_status_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "success?", 0, 0, BF_NONE, TY_BOOL, BOPE_TEMPLATE, "sp_exc_success_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "signo", 0, 0, BF_NONE, TY_INT, BOPE_TEMPLATE, "sp_exc_signo_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "signm", 0, 0, BF_NONE, TY_STRING, BOPE_TEMPLATE, "sp_exc_signm_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "name", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_name_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "errno", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_errno_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "error_code", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_error_code_acc($r)", 0, 0, 0 },
  /* JSON::ParserError#line / #column: an Integer, nil where none was recorded */
  { TY_EXCEPTION, "line", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_parse_line_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "column", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_parse_column_acc($r)", 0, 0, 0 },
  /* LoadError#path / SyntaxError#path: a String, nil where none was recorded */
  { TY_EXCEPTION, "path", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_path_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "result", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_result($r)", 0, 0, 0 },
  /* Encoding::UndefinedConversionError and Encoding::InvalidByteSequenceError readers */
  { TY_EXCEPTION, "source_encoding_name", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_src_name_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "destination_encoding_name", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_dst_name_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "source_encoding", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_src_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "destination_encoding", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_dst_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "error_char", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_char_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "error_bytes", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_bytes_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "readagain_bytes", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_readagain_acc($r)", 0, 0, 0 },
  { TY_EXCEPTION, "incomplete_input?", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_exc_enc_incomplete_acc($r)", 0, 0, 0 },

  /* Process::Tms: four cumulative CPU times, all Float (#3044), fields of
     the by-value struct */
  { TY_TMS, "utime",  0, 0, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "($r).utime", 0, 0, BOPF_BOXED },
  { TY_TMS, "stime",  0, 0, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "($r).stime", 0, 0, BOPF_BOXED },
  { TY_TMS, "cutime", 0, 0, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "($r).cutime", 0, 0, BOPF_BOXED },
  { TY_TMS, "cstime", 0, 0, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "($r).cstime", 0, 0, BOPF_BOXED },

  /* Process::Status (sp_ProcessStatus *). The runtime helpers take the
     status word and answer unboxed scalars, -1 being nil for exitstatus
     and termsig; the call site boxes by the inferred type. #class is the
     class value; it was typed String while no value had this kind, and
     `p $?.class` passed the sp_Class to a string printer. */
  { TY_PROCESS_STATUS, "signaled?",  0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_process_status_signaled_p(sp_process_status_recv($r, \"signaled?\")->status)", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "exited?",    0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_process_status_exited_p(sp_process_status_recv($r, \"exited?\")->status)", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "coredump?",  0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_process_status_coredump_p(sp_process_status_recv($r, \"coredump?\")->status)", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "stopped?",   0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_process_status_stopped_p(sp_process_status_recv($r, \"stopped?\")->status)", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "success?",   0, 0, BF_ANY, TY_POLY,   BOPE_PSTATUS_SUCCESS, NULL, 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "exitstatus", 0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "$<sp_process_status_exitstatus(sp_process_status_recv($r, \"exitstatus\")->status)$>", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "termsig",    0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "$<sp_process_status_termsig(sp_process_status_recv($r, \"termsig\")->status)$>", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "stopsig",    0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "$<sp_process_status_stopsig(sp_process_status_recv($r, \"stopsig\")->status)$>", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "pid",        0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_process_status_recv($r, \"pid\")->pid", 0, 0, BOPF_BOXED },
  { TY_PROCESS_STATUS, "to_s",       0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_process_status_str($r, 0)" },
  { TY_PROCESS_STATUS, "inspect",    0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_process_status_str($r, 1)" },
  { TY_PROCESS_STATUS, "class",      0, 0, BF_ANY, TY_CLASS,  BOPE_CLASS_VALUE, "Process::Status" },
  { TY_PROCESS_STATUS, "==",         0, 0, BF_ANY, TY_BOOL,    BOPE_PSTATUS_EQ },
  { TY_PROCESS_STATUS, "eql?",       0, 0, BF_ANY, TY_BOOL,    BOPE_PSTATUS_EQ },
  /* `$?` is nil (NULL) before any child has been waited for: the readers
     above raise NoMethodError for it (sp_process_status_recv), and to_s,
     inspect, to_i, == and != below answer as nil does */
  { TY_PROCESS_STATUS, "nil?",       0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(($r) == NULL)" },
  /* the raw status word, and Ruby 3.2's #== against it (`$? == 0`) */
  { TY_PROCESS_STATUS, "to_i",       0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; _t$t ? _t$t->status : 0; })" },
  { TY_PROCESS_STATUS, "==",         1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; sp_int _t$u = $i0; _t$t && _t$t->status == _t$u; })", BOP_K(TY_INT) },
  { TY_PROCESS_STATUS, "!=",         1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; sp_int _t$u = $i0; !_t$t || _t$t->status != _t$u; })", BOP_K(TY_INT) },
  /* two statuses: CRuby's #== compares to_i with the other, whose own ==
     answers through it; nil (NULL, before any child) equals only nil */
  { TY_PROCESS_STATUS, "==",         1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; SP_GC_ROOT(_t$t); sp_ProcessStatus *_t$u = $e0; (_t$t && _t$u) ? _t$t->status == _t$u->status : _t$t == _t$u; })", BOP_K(TY_PROCESS_STATUS) },
  { TY_PROCESS_STATUS, "!=",         1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; SP_GC_ROOT(_t$t); sp_ProcessStatus *_t$u = $e0; (_t$t && _t$u) ? _t$t->status != _t$u->status : _t$t != _t$u; })", BOP_K(TY_PROCESS_STATUS) },
  { TY_PROCESS_STATUS, "==",         1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; sp_float _t$u = $f0; _t$t && (sp_float)_t$t->status == _t$u; })", BOP_K(TY_FLOAT) },
  { TY_PROCESS_STATUS, "!=",         1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; sp_float _t$u = $f0; !_t$t || (sp_float)_t$t->status != _t$u; })", BOP_K(TY_FLOAT) },
  { TY_PROCESS_STATUS, "equal?",     1, 1, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "({ sp_ProcessStatus *_t$t = $r; sp_ProcessStatus *_t$u = $e0; _t$t == _t$u; })", BOP_K(TY_PROCESS_STATUS) },

  /* Socket::Option. Spinel carries the integer-valued options only, so the
     readers answer through the int the option holds. #class is typed here
     and emitted by the generic class arm. */
  /* (Socket::Option is socket's: a program without it holds none, and its names answer nothing) */
  { TY_SOCKOPT, "int",     0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_sockopt_int($r)", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "bool",    0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_sockopt_bool($r)", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "data",    0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "($r)->data", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "to_s",    0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "($r)->data", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "linger",  0, 0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_sockopt_linger($r)", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "level",   0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "$[($r)->level$]", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "optname", 0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "($r)->optname", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "family",  0, 0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "($r)->family", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "inspect", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_sockopt_inspect($r)", 0, 0, 0, 0, "socket" },
  { TY_SOCKOPT, "class",   0, 0, BF_ANY, TY_CLASS,  BOPE_NONE, NULL, 0, 0, 0, 0, "socket" },

  /* Addrinfo: the value is immutable, so each reader is a field read. The
     family tests use strcmp, not sp_str_eq: sp_str_eq confirms a hit by
     comparing byte lengths, and the length of a bare C literal is read
     from its s[-1] marker, out of bounds; afname is NUL-free. */
  { TY_ADDRINFO, "ip_address", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_addrinfo_ip_address($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "unix_path", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_addrinfo_unix_path($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "afamily_name", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "($r)->afname", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "afamily", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "($r)->afamily", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "pfamily", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "($r)->pfamily", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ip_port", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "sp_addrinfo_ip_port($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "socktype", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "($r)->socktype", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "protocol", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "($r)->protocol", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv4?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_Addrinfo *_t$t = ($r); (_t$t->afname && strcmp(_t$t->afname, \"AF_INET\") == 0); })", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_Addrinfo *_t$t = ($r); (_t$t->afname && strcmp(_t$t->afname, \"AF_INET6\") == 0); })", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "unix?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_Addrinfo *_t$t = ($r); (_t$t->afname && strcmp(_t$t->afname, \"AF_UNIX\") == 0); })", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ip?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_Addrinfo *_t$t = ($r); (_t$t->afname && (strcmp(_t$t->afname, \"AF_INET\") == 0 || strcmp(_t$t->afname, \"AF_INET6\") == 0)); })", 0, 0, 0, 0, "socket" },
  /* family_addrinfo(host, port) / (path) / (addrinfo): an Addrinfo of the
     receiver's family and type; a wrong count raises in the run time, as the
     right one depends on the receiver's family (sp_addrinfo_family) */
  { TY_ADDRINFO, "family_addrinfo", 0, 0, BF_ANY, TY_ADDRINFO, BOPE_TEMPLATE, "sp_addrinfo_family(($r), sp_box_nil(), sp_box_nil(), 0)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "family_addrinfo", 1, 1, BF_ANY, TY_ADDRINFO, BOPE_TEMPLATE, "sp_addrinfo_family(($r), $b0, sp_box_nil(), 1)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "family_addrinfo", 2, 2, BF_ANY, TY_ADDRINFO, BOPE_TEMPLATE, "sp_addrinfo_family(($r), $b0, $b1, 2)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "family_addrinfo", 3, 3, BF_ANY, TY_ADDRINFO, BOPE_TEMPLATE, "($j2sp_addrinfo_family(($r), $b0, $b1, 3))", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ip_unpack", 0, 0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_addrinfo_ip_unpack($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_to_ipv4", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_addrinfo_ipv6_to_ipv4($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "marshal_dump", 0, 0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_addrinfo_mdump($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "canonname", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "($r)->canonname", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "getnameinfo", 0, 0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_sock_getnameinfo(sp_box_addrinfo($r), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "getnameinfo", 1, 1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_sock_getnameinfo(sp_box_addrinfo($r), $b0)", 0, 0, 0, 0, "socket" },
  /* a Socket of the address's; the block forms, which close it after the
     block, are refused */
  { TY_ADDRINFO, "bind", 0, 0, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_bind($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "listen", 0, 0, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_listen(($r), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "listen", 1, 1, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_listen(($r), $b0)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect", 0, 0, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect(($r), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect", 1, 1, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect(($r), $b0)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_to", 0, 0, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 0, 0, sp_box_nil(), sp_box_nil(), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_to", 1, 1, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 0, 1, $b0, sp_box_nil(), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_to", 2, 2, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 0, 2, $b0, $b1, sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_to", 3, 3, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 0, 3, $b0, $b1, $b2)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_from", 0, 0, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 1, 0, sp_box_nil(), sp_box_nil(), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_from", 1, 1, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 1, 1, $b0, sp_box_nil(), sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_from", 2, 2, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 1, 2, $b0, $b1, sp_box_nil())", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "connect_from", 3, 3, BF_NONE, TY_IO, BOPE_TEMPLATE, "sp_addrinfo_connect_args(($r), 1, 3, $b0, $b1, $b2)", 0, 0, 0, 0, "socket" },

  /* the address classes CRuby's Addrinfo answers (sp_addrinfo_is, lib/sp_io.c) */
  { TY_ADDRINFO, "ipv4_loopback?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 0)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv4_multicast?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 1)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv4_private?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 2)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_loopback?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 3)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_multicast?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 4)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_linklocal?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 5)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_sitelocal?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 6)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_unique_local?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 7)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_unspecified?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 8)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_v4compat?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 9)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_v4mapped?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 10)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_mc_nodelocal?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 11)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_mc_linklocal?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 12)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_mc_sitelocal?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 13)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_mc_orglocal?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 14)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "ipv6_mc_global?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_addrinfo_is(($r), 15)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "to_sockaddr", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_addrinfo_to_sockaddr($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "inspect_sockaddr", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_addrinfo_inspect_sockaddr($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "inspect", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_addrinfo_inspect($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "to_s", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_addrinfo_to_sockaddr($r)", 0, 0, 0, 0, "socket" },
  { TY_ADDRINFO, "class", 0, 0, BF_ANY, TY_CLASS, BOPE_NONE, NULL, 0, 0, 0, 0, "socket" },

  /* Time (sp_Time, a value): readers of the receiver, rendered once. Each
     ignores its arguments, as the arms they replace did; #class is typed as
     String here, as it always has been. */
  { TY_TIME, "frozen?",    0,   0, BF_ANY, TY_BOOL,   BOPE_NONE },  /* emit_value_recv_call */
  { TY_TIME, "freeze",     0,   0, BF_ANY, TY_TIME,   BOPE_NONE },
  { TY_TIME, "year",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_year($r)" },
  { TY_TIME, "mon",        0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_mon($r)" },
  { TY_TIME, "month",      0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_mon($r)" },
  { TY_TIME, "day",        0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_mday($r)" },
  { TY_TIME, "mday",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_mday($r)" },
  { TY_TIME, "hour",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_hour($r)" },
  { TY_TIME, "min",        0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_min($r)" },
  { TY_TIME, "sec",        0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_sec($r)" },
  { TY_TIME, "wday",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_wday($r)" },
  { TY_TIME, "yday",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_yday($r)" },
  { TY_TIME, "_dump",      0, 1,   BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_time_mdump($r)" },
  { TY_TIME, "to_i",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "($r)->tv_sec" },
  { TY_TIME, "tv_sec",     0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "($r)->tv_sec" },
  { TY_TIME, "tv_usec",    0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "((sp_int)($r)->tv_nsec / 1000)" },
  { TY_TIME, "usec",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "((sp_int)($r)->tv_nsec / 1000)" },
  { TY_TIME, "tv_nsec",    0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "((sp_int)($r)->tv_nsec)" },
  { TY_TIME, "nsec",       0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "((sp_int)($r)->tv_nsec)" },
  { TY_TIME, "utc?",       0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(($r)->is_utc == 1)" },
  { TY_TIME, "gmt?",       0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(($r)->is_utc == 1)" },
  { TY_TIME, "dst?",       0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_isdst($r) != 0)" },
  { TY_TIME, "isdst",      0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_isdst($r) != 0)" },
  { TY_TIME, "utc_offset", 0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_utc_offset($r)" },
  { TY_TIME, "gmt_offset", 0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_utc_offset($r)" },
  { TY_TIME, "gmtoff",     0, 127, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_time_utc_offset($r)" },
  { TY_TIME, "inspect",    0, 127, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_time_inspect_v($r)" },
  { TY_TIME, "to_s",       0, 127, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_time_to_s_v($r)" },
  { TY_TIME, "zone",       0, 127, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_time_zone($r)", 0, 0, BOPF_MAY_NIL },
  { TY_TIME, "class",      0, 127, BF_ANY, TY_CLASS,  BOPE_CLASS_VALUE, "Time" },
  { TY_TIME, "getgm",      0, 127, BF_ANY, TY_TIME,   BOPE_TEMPLATE, "sp_time_utc($r)" },
  { TY_TIME, "sunday?",    0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 0)" },
  { TY_TIME, "monday?",    0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 1)" },
  { TY_TIME, "tuesday?",   0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 2)" },
  { TY_TIME, "wednesday?", 0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 3)" },
  { TY_TIME, "thursday?",  0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 4)" },
  { TY_TIME, "friday?",    0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 5)" },
  { TY_TIME, "saturday?",  0, 127, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(sp_time_wday($r) == 6)" },
  { TY_TIME, "asctime",    0, 127, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_time_strftime($r, \"%a %b %e %H:%M:%S %Y\")" },
  { TY_TIME, "ctime",      0, 127, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_time_strftime($r, \"%a %b %e %H:%M:%S %Y\")" },

  /* MatchData (sp_MatchData *, NULL for no match): the readers of the
     receiver, rendered once; the BOPE_NONE rows type calls whose arms render
     an argument and stay in emit_value_recv_call. #[] and
     named_captures(symbolize_names:) are typed by the argument there. A
     name with no row is refused unless Object is reopened with it. */
  { TY_MATCHDATA, "inspect",          0,   0, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_inspect($r)" },  /* #2500 */
  { TY_MATCHDATA, "to_s",             0, 127, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_to_s($r)" },
  { TY_MATCHDATA, "pre_match",        0, 127, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_pre_match($r)" },
  { TY_MATCHDATA, "post_match",       0, 127, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_post_match($r)" },
  { TY_MATCHDATA, "string",           0,   0, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_string($r)" },
  { TY_MATCHDATA, "string",           1, 127, BF_ANY, TY_STRING,         BOPE_NONE },
  { TY_MATCHDATA, "names",            0,   0, BF_ANY, TY_STR_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_names($r)" },
  { TY_MATCHDATA, "names",            1, 127, BF_ANY, TY_STR_ARRAY,      BOPE_NONE },
  { TY_MATCHDATA, "regexp",           0,   0, BF_ANY, TY_REGEX,          BOPE_TEMPLATE, "((mrb_regexp_pattern *)($r)->pat)" },  /* #2499 */
  { TY_MATCHDATA, "length",           0,   0, BF_ANY, TY_INT,            BOPE_TEMPLATE, "sp_MatchData_length($r)" },
  { TY_MATCHDATA, "length",           1, 127, BF_ANY, TY_INT,            BOPE_NONE },
  { TY_MATCHDATA, "size",             0,   0, BF_ANY, TY_INT,            BOPE_TEMPLATE, "sp_MatchData_length($r)" },
  { TY_MATCHDATA, "size",             1, 127, BF_ANY, TY_INT,            BOPE_NONE },
  { TY_MATCHDATA, "captures",         0, 127, BF_ANY, TY_POLY_ARRAY,     BOPE_TEMPLATE, "sp_MatchData_captures($r)" },
  { TY_MATCHDATA, "to_a",             0, 127, BF_ANY, TY_POLY_ARRAY,     BOPE_TEMPLATE, "sp_MatchData_to_a($r)" },
  { TY_MATCHDATA, "deconstruct",      0,   0, BF_ANY, TY_POLY_ARRAY,     BOPE_TEMPLATE, "sp_MatchData_captures($r)" },
  { TY_MATCHDATA, "values_at",        0,   0, BF_ANY, TY_POLY_ARRAY,     BOPE_TEMPLATE, "((void)($r), sp_PolyArray_new())" },  /* selects nothing (#3846) */
  { TY_MATCHDATA, "values_at",        1, 127, BF_ANY, TY_POLY_ARRAY,     BOPE_NONE },
  { TY_MATCHDATA, "named_captures",   0,   0, BF_ANY, TY_STR_POLY_HASH,  BOPE_TEMPLATE, "sp_md_named_captures($r)", 0, 0, BOPF_KEYWORDS },
  { TY_MATCHDATA, "named_captures",   2, 127, BF_ANY, TY_STR_POLY_HASH,  BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_MATCHDATA, "nil?",             0, 127, BF_ANY, TY_BOOL,           BOPE_TEMPLATE, "($r == 0)" },
  { TY_MATCHDATA, "hash",             0,   0, BF_ANY, TY_INT,            BOPE_TEMPLATE, "sp_MatchData_hash($r)" },  /* content-based (#3014) */
  { TY_MATCHDATA, "frozen?",          0,   0, BF_ANY, TY_BOOL,           BOPE_TEMPLATE,
    "({ sp_MatchData *_md = ($r); _md ? sp_gc_is_frozen((void *)_md) : (sp_bool)1; })" },  /* the bit freeze sets (#3638); nil is frozen */
  { TY_MATCHDATA, "freeze",           0,   0, BF_ANY, TY_MATCHDATA,      BOPE_TEMPLATE, "((sp_MatchData *)sp_gc_freeze((void *)($r)))" },
  { TY_MATCHDATA, "==",              1,   1, BF_ANY, TY_BOOL,           BOPE_TEMPLATE, "sp_MatchData_eq($r, $e0)", BOP_K(TY_MATCHDATA) },
  /* (any other argument boxed: equal where it holds an equal MatchData, a
     nilable one included) */
  { TY_MATCHDATA, "==",              1,   1, BF_ANY, TY_BOOL,           BOPE_TEMPLATE,
    "({ sp_MatchData *_t$t = $r; sp_RbVal _t$u = $b0; _t$u.tag == SP_TAG_OBJ && _t$u.cls_id == SP_BUILTIN_MATCHDATA && _t$u.v.p && sp_MatchData_eq(_t$t, (sp_MatchData *)_t$u.v.p); })", TY_UNKNOWN },
  { TY_MATCHDATA, "eql?",            1,   1, BF_ANY, TY_BOOL,           BOPE_TEMPLATE, "sp_MatchData_eq($r, $e0)", BOP_K(TY_MATCHDATA) },
  { TY_MATCHDATA, "eql?",            1,   1, BF_ANY, TY_BOOL,           BOPE_TEMPLATE,
    "({ sp_MatchData *_t$t = $r; sp_RbVal _t$u = $b0; _t$u.tag == SP_TAG_OBJ && _t$u.cls_id == SP_BUILTIN_MATCHDATA && _t$u.v.p && sp_MatchData_eq(_t$t, (sp_MatchData *)_t$u.v.p); })", TY_UNKNOWN },
  { TY_MATCHDATA, "[]",              1,   2, BF_ANY, TY_UNKNOWN,        BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "match",           1,   1, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_aref_name($r, sp_sym_to_s($e0))", BOP_K(TY_SYMBOL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "match",           1,   1, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_aref_name($r, $e0)", BOP_K(TY_STRING), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "match",           1,   1, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_match_poly($r, $b0)", BOP_K(TY_POLY) | BOP_K(TY_NIL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "match",           1,   1, BF_ANY, TY_STRING,         BOPE_TEMPLATE, "sp_MatchData_match($r, $i0)", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "match_length",    1,   1, BF_ANY, TY_POLY,           BOPE_TEMPLATE, "sp_MatchData_match_length_name($r, sp_sym_to_s($e0))", BOP_K(TY_SYMBOL) },
  { TY_MATCHDATA, "match_length",    1,   1, BF_ANY, TY_POLY,           BOPE_TEMPLATE, "sp_MatchData_match_length_name($r, $e0)", BOP_K(TY_STRING) },
  { TY_MATCHDATA, "match_length",    1,   1, BF_ANY, TY_POLY,           BOPE_TEMPLATE, "sp_MatchData_match_length_poly($r, $b0)", BOP_K(TY_POLY) | BOP_K(TY_NIL) },
  { TY_MATCHDATA, "match_length",    1,   1, BF_ANY, TY_POLY,           BOPE_TEMPLATE, "sp_MatchData_match_length($r, $i0)", TY_UNKNOWN },
  { TY_MATCHDATA, "deconstruct_keys", 1,   1, BF_ANY, TY_SYM_POLY_HASH,  BOPE_TEMPLATE, "sp_md_deconstruct_keys($r, $b0)", TY_UNKNOWN },
  { TY_MATCHDATA, "begin",           1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_begin_name($r, sp_sym_to_s($e0))$>", BOP_K(TY_SYMBOL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "begin",           1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_begin_name($r, $e0)$>", BOP_K(TY_STRING), 0, BOPF_MAY_NIL },
  /* a boxed selector: a Symbol or a String names a group, anything else
     converts to an index (the *_poly helpers, as for bytebegin below) */
  { TY_MATCHDATA, "begin",           1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_begin_poly($r, $b0)$>", BOP_K(TY_POLY) | BOP_K(TY_NIL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "begin",           1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_begin($r, $i0)$>", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "end",             1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_end_name($r, sp_sym_to_s($e0))$>", BOP_K(TY_SYMBOL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "end",             1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_end_name($r, $e0)$>", BOP_K(TY_STRING), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "end",             1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_end_poly($r, $b0)$>", BOP_K(TY_POLY) | BOP_K(TY_NIL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "end",             1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_end($r, $i0)$>", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "offset",          1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_offset_name($r, sp_sym_to_s($e0))", BOP_K(TY_SYMBOL) },
  { TY_MATCHDATA, "offset",          1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_offset_name($r, $e0)", BOP_K(TY_STRING) },
  { TY_MATCHDATA, "offset",          1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_offset_poly($r, $b0)", BOP_K(TY_POLY) | BOP_K(TY_NIL) },
  { TY_MATCHDATA, "offset",          1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_offset($r, $i0)", TY_UNKNOWN },
  { TY_MATCHDATA, "bytebegin",       1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_bytebegin_name($r, sp_sym_to_s($e0))$>", BOP_K(TY_SYMBOL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "bytebegin",       1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_bytebegin_name($r, $e0)$>", BOP_K(TY_STRING), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "bytebegin",       1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_bytebegin_poly($r, $b0)$>", BOP_K(TY_POLY) | BOP_K(TY_NIL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "bytebegin",       1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_bytebegin($r, $i0)$>", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "byteend",         1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_byteend_name($r, sp_sym_to_s($e0))$>", BOP_K(TY_SYMBOL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "byteend",         1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_byteend_name($r, $e0)$>", BOP_K(TY_STRING), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "byteend",         1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_byteend_poly($r, $b0)$>", BOP_K(TY_POLY) | BOP_K(TY_NIL), 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "byteend",         1,   1, BF_ANY, TY_INT,            BOPE_TEMPLATE, "$<sp_MatchData_byteend($r, $i0)$>", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_MATCHDATA, "byteoffset",      1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_byteoffset_name($r, sp_sym_to_s($e0))", BOP_K(TY_SYMBOL) },
  { TY_MATCHDATA, "byteoffset",      1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_byteoffset_name($r, $e0)", BOP_K(TY_STRING) },
  { TY_MATCHDATA, "byteoffset",      1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_byteoffset_poly($r, $b0)", BOP_K(TY_POLY) | BOP_K(TY_NIL) },
  { TY_MATCHDATA, "byteoffset",      1,   1, BF_ANY, TY_INT_ARRAY,      BOPE_TEMPLATE, "sp_MatchData_byteoffset($r, $i0)", TY_UNKNOWN },
  { TY_MATCHDATA, "begin",            0, 127, BF_ANY, TY_INT,            BOPE_NONE },
  { TY_MATCHDATA, "end",              0, 127, BF_ANY, TY_INT,            BOPE_NONE },
  { TY_MATCHDATA, "bytebegin",        0, 127, BF_ANY, TY_INT,            BOPE_NONE },
  { TY_MATCHDATA, "byteend",          0, 127, BF_ANY, TY_INT,            BOPE_NONE },
  { TY_MATCHDATA, "offset",           0, 127, BF_ANY, TY_INT_ARRAY,      BOPE_NONE },
  { TY_MATCHDATA, "byteoffset",       0, 127, BF_ANY, TY_INT_ARRAY,      BOPE_NONE },

  /* Complex (sp_Complex, by value: re, im and the fl bits that say which
     component is Integer-classed). real/imaginary/abs box to poly, each
     component keeping its CRuby class. % and modulo raise NoMethodError
     and are typed Complex only so the raise has a consistent slot (#2618).
     nonzero? is self or nil; infinite? and <=> answer nil beside the
     value (sp_oint). Inference typed most names for any arity where
     codegen emits one, so such a name has its codegen rows and a wider
     BOPE_NONE row after them. */
#define CX_NUM  (BOP_K(TY_COMPLEX) | BOP_K(TY_INT) | BOP_K(TY_FLOAT) | BOP_K(TY_RATIONAL) | BOP_K(TY_POLY))
/* The operand kinds of the operators analyze_raise.c reads as non-raising (BOPF_NO_RAISE): numbers, and the
   scalars an == compares */
#define BOPK_NUMERIC  (BOP_K(TY_INT) | BOP_K(TY_FLOAT))
#define BOPK_SCALAR5  (BOP_K(TY_INT) | BOP_K(TY_FLOAT) | BOP_K(TY_BOOL) | BOP_K(TY_SYMBOL) | BOP_K(TY_NIL))
/* the TypeError names the operand as CRuby does (sp_cmperr_desc): a
   special constant (nil, true, false, an Integer, a Float, a Symbol) by its
   inspect, anything else by its class */
#define CX_TYPEERROR "((void)($r), (sp_raise_cls(\"TypeError\", sp_sprintf(\"%s can't be coerced into Complex\", sp_cmperr_desc($b0))), sp_complex_new(0, 0, 0)))"
  { TY_COMPLEX, "real",        0, 127, BF_ANY, TY_POLY,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_complex_re_box(_t$t); })" },
  { TY_COMPLEX, "imaginary",   0, 127, BF_ANY, TY_POLY,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_complex_im_box(_t$t); })" },
  { TY_COMPLEX, "imag",        0, 127, BF_ANY, TY_POLY,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_complex_im_box(_t$t); })" },
  { TY_COMPLEX, "conjugate",   0, 127, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_conjugate($r)" },
  { TY_COMPLEX, "conj",        0, 127, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_conjugate($r)" },
  /* abs/abs2: the CRuby class depends on the component classes (Integer
     via the zero-component shortcut / all-Integer abs2) */
  { TY_COMPLEX, "abs",         0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "sp_complex_abs_v($r)" },
  { TY_COMPLEX, "abs",         0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_COMPLEX, "magnitude",   0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "sp_complex_abs_v($r)" },
  { TY_COMPLEX, "magnitude",   0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_COMPLEX, "abs2",        0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "sp_complex_abs2_v($r)" },
  { TY_COMPLEX, "abs2",        0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_COMPLEX, "arg",         0,   0, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; atan2(sp_complex_im_f(_t$t), sp_complex_re_f(_t$t)); })" },
  { TY_COMPLEX, "arg",         0, 127, BF_ANY, TY_FLOAT,      BOPE_NONE },
  { TY_COMPLEX, "angle",       0,   0, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; atan2(sp_complex_im_f(_t$t), sp_complex_re_f(_t$t)); })" },
  { TY_COMPLEX, "angle",       0, 127, BF_ANY, TY_FLOAT,      BOPE_NONE },
  { TY_COMPLEX, "phase",       0,   0, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; atan2(sp_complex_im_f(_t$t), sp_complex_re_f(_t$t)); })" },
  { TY_COMPLEX, "phase",       0, 127, BF_ANY, TY_FLOAT,      BOPE_NONE },
  /* instance #polar ([abs, arg]) and #rect ([re, im]): poly pairs, since
     each element's class follows its component */
  { TY_COMPLEX, "polar",       0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_PolyArray *_t$u = sp_PolyArray_new(); SP_GC_ROOT(_t$u);"
    " sp_PolyArray_push(_t$u, sp_complex_abs_v(_t$t));"
    " sp_PolyArray_push(_t$u, sp_box_float(atan2(sp_complex_im_f(_t$t), sp_complex_re_f(_t$t)))); _t$u; })" },
  { TY_COMPLEX, "polar",       0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  { TY_COMPLEX, "rectangular", 0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_PolyArray *_t$u = sp_PolyArray_new(); SP_GC_ROOT(_t$u);"
    " sp_PolyArray_push(_t$u, sp_complex_re_box(_t$t));"
    " sp_PolyArray_push(_t$u, sp_complex_im_box(_t$t)); _t$u; })" },
  { TY_COMPLEX, "rect",        0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_PolyArray *_t$u = sp_PolyArray_new(); SP_GC_ROOT(_t$u);"
    " sp_PolyArray_push(_t$u, sp_complex_re_box(_t$t));"
    " sp_PolyArray_push(_t$u, sp_complex_im_box(_t$t)); _t$u; })" },
  { TY_COMPLEX, "-@",          0,   0, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_neg($r)" },
  { TY_COMPLEX, "-@",          0, 127, BF_ANY, TY_COMPLEX,    BOPE_NONE },
  { TY_COMPLEX, "+@",          0,   0, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "$r" },
  { TY_COMPLEX, "+@",          0, 127, BF_ANY, TY_COMPLEX,    BOPE_NONE },
  { TY_COMPLEX, "to_c",        0,   0, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "$r" },
  { TY_COMPLEX, "to_c",        0, 127, BF_ANY, TY_COMPLEX,    BOPE_NONE },
  { TY_COMPLEX, "to_s",        0, 127, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_complex_to_s($r)" },
  { TY_COMPLEX, "inspect",     0, 127, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_complex_inspect($r)" },
  /* arithmetic by the operand's kind. Dividing by a real scalar divides
     each component: a Float divisor yields Infinity at 0 (IEEE), an Integer
     divisor raises ZeroDivisionError at 0; a boxed divisor makes the same
     choice at run time (the conjugate formula would answer NaN+NaN*i for
     a boxed zero). Any other numeric operand is lifted to a Complex; a
     non-numeric one raises TypeError, not a compile abort (#2963). A poly
     exponent is not modeled here. */
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_real($r, (sp_float)($e0))", BOP_K(TY_FLOAT) },
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_int($r, (sp_int)($e0))", BOP_K(TY_INT) },
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_q($r, $e0)", BOP_K(TY_RATIONAL) },
  /* (a boxed operand that is no number takes the boxed operator's coerce and TypeError, sp_complex_op_poly) */
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_op_poly($r, $b0, '/')", BOP_K(TY_POLY) },
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_poly($r, $b0)", BOP_K(TY_BIGINT) },
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div($r, $c0)", CX_NUM },
  { TY_COMPLEX, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, CX_TYPEERROR },
  { TY_COMPLEX, "/",   0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  { TY_COMPLEX, "+",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_op_poly($r, $b0, '+')", BOP_K(TY_POLY) },
  { TY_COMPLEX, "+",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_add($r, $c0)", CX_NUM },
  /* (a Bignum is a part past sp_int: RangeError, as sp_poly_as_complex makes it) */
  { TY_COMPLEX, "+",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; sp_complex_add(_t$t, sp_poly_as_complex($b0)); })", BOP_K(TY_BIGINT) },
  { TY_COMPLEX, "+",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, CX_TYPEERROR },
  { TY_COMPLEX, "+",   0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  { TY_COMPLEX, "-",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_op_poly($r, $b0, '-')", BOP_K(TY_POLY) },
  { TY_COMPLEX, "-",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_sub($r, $c0)", CX_NUM },
  { TY_COMPLEX, "-",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; sp_complex_sub(_t$t, sp_poly_as_complex($b0)); })", BOP_K(TY_BIGINT) },
  { TY_COMPLEX, "-",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, CX_TYPEERROR },
  { TY_COMPLEX, "-",   0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  /* a real argument multiplies each part, so each keeps its kind:
     Complex(1.0, 2) * 3 is (3.0+6i) */
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_mul_i($r, (sp_int)($e0))", BOP_K(TY_INT) },
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_mul_q($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_mul_r($r, (sp_float)($e0), 1)", BOP_K(TY_FLOAT) },
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_op_poly($r, $b0, '*')", BOP_K(TY_POLY) },
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_mul_poly($r, $b0)", BOP_K(TY_BIGINT) },
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_mul($r, $c0)", CX_NUM },
  { TY_COMPLEX, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, CX_TYPEERROR },
  { TY_COMPLEX, "*",   0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  /* (Complex#quo is Complex#/) */
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_real($r, (sp_float)($e0))", BOP_K(TY_FLOAT) },
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_int($r, (sp_int)($e0))", BOP_K(TY_INT) },
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_q($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_op_poly($r, $b0, 'q')", BOP_K(TY_POLY) },
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div_poly($r, $b0)", BOP_K(TY_BIGINT) },
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div($r, $c0)", CX_NUM },
  { TY_COMPLEX, "quo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, CX_TYPEERROR },
  { TY_COMPLEX, "quo", 0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  /* a whole-number Rational exponent stays exact (integer pow); a
     fractional one computes in floats (#2962) */
  { TY_COMPLEX, "**",  1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_pow($r, (sp_int)($e0))", BOP_K(TY_INT) },
  { TY_COMPLEX, "**",  1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_pow_f($r, $e0)", BOP_K(TY_FLOAT) },
  { TY_COMPLEX, "**",  1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_pow_c($r, $c0)", BOP_K(TY_COMPLEX) },
  { TY_COMPLEX, "**",  1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_pow_rational($r, $e0)", BOP_K(TY_RATIONAL) },
  /* a boxed exponent (or a Bignum, boxed): sp_poly_pow picks the form by its class at run time
     and answers a boxed Complex for a Complex base, which the row's
     Complex result unboxes (the boxed answer went into sp_box_complex) */
  { TY_COMPLEX, "**",  1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_as_complex(sp_poly_pow(sp_box_complex(_t$t), _t$u)); })",
    BOP_K(TY_POLY) | BOP_K(TY_BIGINT) },
  { TY_COMPLEX, "**",  1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, CX_TYPEERROR },
  { TY_COMPLEX, "**",  0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  /* Complex has no modulo: NoMethodError, not a compile abort (#2618) */
  { TY_COMPLEX, "%",      1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE,
    "((void)($r), (void)($e0), (sp_raise_cls(\"NoMethodError\", \"undefined method '%' for an instance of Complex\"), sp_complex_new(0, 0, 0)))" },
  { TY_COMPLEX, "%",      0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  { TY_COMPLEX, "modulo", 1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE,
    "((void)($r), (void)($e0), (sp_raise_cls(\"NoMethodError\", \"undefined method 'modulo' for an instance of Complex\"), sp_complex_new(0, 0, 0)))" },
  { TY_COMPLEX, "modulo", 0, 127, BF_ANY, TY_COMPLEX, BOPE_NONE },
  /* to_i/to_f/to_r require a zero imaginary part (RangeError otherwise);
     numerator/denominator model the Integer-component case (den 1) */
  { TY_COMPLEX, "to_i",        0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE, "sp_complex_to_int($r)" },
  { TY_COMPLEX, "to_i",        0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  { TY_COMPLEX, "to_int",      0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE, "sp_complex_to_int($r)" },
  { TY_COMPLEX, "to_int",      0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  { TY_COMPLEX, "to_f",        0,   0, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "sp_complex_to_f($r)" },
  { TY_COMPLEX, "to_f",        0, 127, BF_ANY, TY_FLOAT,      BOPE_NONE },
  { TY_COMPLEX, "to_r",        0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "sp_complex_to_r($r)" },
  { TY_COMPLEX, "to_r",        0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  /* the real parts when neither side has an imaginary part; nil for a NaN
     or an operand that is no number, and a Rational or a Bignum compares by
     its value (sp_complex_cmp_poly) */
  { TY_COMPLEX, "<=>",         1,   1, BF_ANY, TY_INT,        BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; sp_complex_cmp_poly(_t$t, _t$u); })" },
  { TY_COMPLEX, "zero?",       0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; (sp_complex_re_f(_t$t) == SP_FLT(0.0) && sp_complex_im_f(_t$t) == SP_FLT(0.0)); })" },
  { TY_COMPLEX, "zero?",       0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_COMPLEX, "nonzero?",    0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; (sp_complex_re_f(_t$t) != SP_FLT(0.0) || sp_complex_im_f(_t$t) != SP_FLT(0.0)) ? sp_box_complex(_t$t) : sp_box_nil(); })" },
  { TY_COMPLEX, "nonzero?",    0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_COMPLEX, "real?",       0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_COMPLEX, "real?",       0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_COMPLEX, "integer?",    0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_COMPLEX, "integer?",    0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_COMPLEX, "finite?",     0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "({ sp_Complex _t$t = $r; (isfinite(sp_complex_re_f(_t$t)) && isfinite(sp_complex_im_f(_t$t))); })" },
  { TY_COMPLEX, "finite?",     0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_COMPLEX, "infinite?",   0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; (isinf(sp_complex_re_f(_t$t)) || isinf(sp_complex_im_f(_t$t))) ? sp_oint_of(1) : sp_oint_nil(); })" },
  { TY_COMPLEX, "infinite?",   0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  /* eql? / equal? on the unboxed value: component equality against a
     Complex (eql? also compares the component classes; the struct has no
     object identity, so a self-reference compares equal, matching the
     common x.equal?(x) probe), constant false against anything else */
  { TY_COMPLEX, "eql?",        1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_Complex _t$u = $e0; sp_complex_eql(&_t$t, &_t$u); })",
    BOP_K(TY_COMPLEX) },
  { TY_COMPLEX, "eql?",        1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_COMPLEX, "eql?",        0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_COMPLEX, "equal?",      1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "sp_complex_eq($r, $e0)", BOP_K(TY_COMPLEX) },
  { TY_COMPLEX, "equal?",      1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), 0)" },
  /* rationalize takes an optional eps: the real part's #rationalize when the
     imaginary part is an exact zero (sp_complex_rationalize) (#2556) */
  { TY_COMPLEX, "rationalize", 0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "sp_complex_rationalize($r, 0, sp_box_nil())" },
  { TY_COMPLEX, "rationalize", 1,   1, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; sp_complex_rationalize(_t$t, 1, _t$u); })" },
  { TY_COMPLEX, "numerator",   0,   0, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_numerator($r)" },
  { TY_COMPLEX, "numerator",   0, 127, BF_ANY, TY_COMPLEX,    BOPE_NONE },
  { TY_COMPLEX, "denominator", 0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE, "sp_complex_denominator($r)" },
  { TY_COMPLEX, "denominator", 0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  /* fdiv by a Complex is ordinary complex division in floats (#2555);
     boxed/Rational/Bignum/custom-coerce operands route through sp_poly_fdiv_v,
     which raises TypeError on non-numeric values without #coerce (#2964) */
  { TY_COMPLEX, "fdiv",        1,   1, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_div_real($r, (sp_float)($e0))", BOP_K(TY_INT) | BOP_K(TY_FLOAT) },
  { TY_COMPLEX, "fdiv",        1,   1, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_fdiv($r, $e0)", BOP_K(TY_COMPLEX) },
  { TY_COMPLEX, "fdiv",        1,   1, BF_ANY, TY_POLY,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_fdiv_v(sp_box_complex(_t$t), _t$u); })" },
  { TY_COMPLEX, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t);"
    " sp_PolyArray_push(_t$t, sp_box_complex($c0)); sp_PolyArray_push(_t$t, sp_box_complex($r)); _t$t; })",
    BOP_K(TY_INT) | BOP_K(TY_FLOAT) | BOP_K(TY_COMPLEX) | BOP_K(TY_RATIONAL) },
  { TY_COMPLEX, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ (void)($r); (void)($e0); sp_raise_cls(\"TypeError\", \"can't be coerced into Complex\"); sp_PolyArray_new(); })", BOP_K(TY_BIGINT) },
  /* any other operand: the runtime's Complex#coerce (sp_poly_coerce), the
     receiver boxed and both held while the other is made */
  { TY_COMPLEX, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_complex($r); SP_GC_ROOT_RBVAL(_t$t); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u);"
    " (sp_PolyArray *)sp_poly_coerce(_t$t, _t$u).v.p; })" },
  /* == against a non-numeric value is always false (!= true); the operand
     still evaluates for its side effects (#2557). A boxed operand is
     a number or not at run time: one that is no number is unequal, unless
     it is a program's object or a rescued exception whose == says so. */
  { TY_COMPLEX, "==",          1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_eq(sp_box_complex(_t$t), _t$u); })", BOP_K(TY_POLY) | BOP_K(TY_EXCEPTION) },
  { TY_COMPLEX, "==",          1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "(sp_complex_eq($r, $c0))", CX_NUM },
  { TY_COMPLEX, "==",          1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (void)($b0), 0)" },
  { TY_COMPLEX, "==",          0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  /* Complex#=== is Kernel#===, which is #== */
  { TY_COMPLEX, "===",         1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_eq(sp_box_complex(_t$t), _t$u); })", BOP_K(TY_POLY) | BOP_K(TY_EXCEPTION) },
  { TY_COMPLEX, "===",         1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "(sp_complex_eq($r, $c0))", CX_NUM },
  { TY_COMPLEX, "===",         1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (void)($b0), 0)" },
  { TY_COMPLEX, "===",         0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_COMPLEX, "!=",          1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_Complex _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); !sp_poly_eq(sp_box_complex(_t$t), _t$u); })", BOP_K(TY_POLY) | BOP_K(TY_EXCEPTION) },
  { TY_COMPLEX, "!=",          1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "(!sp_complex_eq($r, $c0))", CX_NUM },
  { TY_COMPLEX, "!=",          1,   1, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (void)($b0), 1)" },
  { TY_COMPLEX, "!=",          0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
#undef CX_NUM
#undef CX_TYPEERROR

  /* Rational (sp_Rational, by value: num and den). The operators state their
     result by the argument's kind, which the rows' guards split. A
     round/truncate/floor/ceil with a digit count answers by the digit
     count's value (an Integer literal above zero keeps the Rational), which
     no kind carries: those rows leave inference to infer_numeric_call
     (TY_UNKNOWN). Rational#i holds two floats where CRuby keeps the exact
     Rational (#2706). The operators against a Float are mostly claimed
     first by the Float <op> Rational arm, which sits above the lookup.
     The operand a guard does not name falls to rows after the guarded
     ones, which only type the call (BOPE_NONE, codegen emits a boxed or
     other operand elsewhere): a boxed operand folds through
     sp_poly_<op>, whose value is boxed, so it stays poly (typing it
     Rational handed an sp_RbVal to sp_rational_inspect), and any other
     kind a guard can name gets the Rational (a Float for **). An operand
     of a kind with no bit in a guard (a user object, an Array of them)
     finds no row, and the rule after the lookup answers it. */
#define RAT_IR  (BOP_K(TY_RATIONAL) | BOP_K(TY_INT))
#define RAT_NOT_POLY (~BOP_K(TY_POLY))   /* every other kind a guard can name */
  { TY_RATIONAL, "numerator",   0, 127, BF_ANY, TY_INT,        BOPE_TEMPLATE, "($r).num" },
  { TY_RATIONAL, "denominator", 0, 127, BF_ANY, TY_INT,        BOPE_TEMPLATE, "($r).den" },
  { TY_RATIONAL, "to_s",        0, 127, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_rational_to_s($r)" },
  { TY_RATIONAL, "inspect",     0, 127, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_rational_inspect($r)" },
  { TY_RATIONAL, "to_f",        0,   0, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "sp_rational_to_f($r)" },
  { TY_RATIONAL, "to_f",        0, 127, BF_ANY, TY_FLOAT,      BOPE_NONE },
  { TY_RATIONAL, "to_r",        0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "$r" },
  { TY_RATIONAL, "to_r",        0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "rationalize", 0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "$r" },
  /* rationalize(eps): the simplest rational within eps of self, by the
     Float path (it builds the [self-eps, self+eps] interval) (#3057) */
  { TY_RATIONAL, "rationalize", 1,   1, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE,
    "sp_rational_rationalize($r, sp_rational_to_f($e0), 1)", BOP_K(TY_RATIONAL) },
  /* a Complex epsilon: refused, as the Float conversion refuses it */
  { TY_RATIONAL, "rationalize", 1,   1, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE,
    "sp_rational_rationalize($r, $f0, 0)", BOP_K(TY_COMPLEX) },
  /* any other epsilon: Float#rationalize's emitter, which raises the
     NoMethodError for #abs CRuby raises for a value that is no number */
  { TY_RATIONAL, "rationalize", 1,   1, BF_ANY, TY_RATIONAL,   BOPE_FLOAT_RATIONALIZE },
  { TY_RATIONAL, "rationalize", 0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "to_i",        0, 127, BF_ANY, TY_INT,        BOPE_TEMPLATE, "(($r).num / ($R).den)" },
  { TY_RATIONAL, "to_int",      0, 127, BF_ANY, TY_INT,        BOPE_TEMPLATE, "(($r).num / ($R).den)" },
  { TY_RATIONAL, "truncate",    0,   0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "(($r).num / ($R).den)" },
  { TY_RATIONAL, "round",       0,   0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_rational_round_i($r)", 0, 0, BOPF_KEYWORDS },
  { TY_RATIONAL, "floor",       0,   0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_rational_floor_i($r)" },
  { TY_RATIONAL, "ceil",        0,   0, BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_rational_ceil_i($r)" },
  { TY_RATIONAL, "round",       1,   2, BF_ANY, TY_UNKNOWN,    BOPE_RATIONAL_ROUND, NULL, 0, 0, BOPF_INFERRED | BOPF_KEYWORDS },  /* a count literal's value picks Integer or Rational (infer_numeric_call) */
  { TY_RATIONAL, "truncate",    1,   2, BF_ANY, TY_UNKNOWN,    BOPE_RATIONAL_ROUND, NULL, 0, 0, BOPF_INFERRED },  /* a count literal's value picks Integer or Rational (infer_numeric_call) */
  { TY_RATIONAL, "floor",       1,   2, BF_ANY, TY_UNKNOWN,    BOPE_RATIONAL_ROUND, NULL, 0, 0, BOPF_INFERRED },  /* a count literal's value picks Integer or Rational (infer_numeric_call) */
  { TY_RATIONAL, "ceil",        1,   2, BF_ANY, TY_UNKNOWN,    BOPE_RATIONAL_ROUND, NULL, 0, 0, BOPF_INFERRED },  /* a count literal's value picks Integer or Rational (infer_numeric_call) */
  { TY_RATIONAL, "zero?",       0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "(($r).num == 0)" },
  { TY_RATIONAL, "zero?",       0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_RATIONAL, "positive?",   0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "(($r).num > 0)" },
  { TY_RATIONAL, "positive?",   0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_RATIONAL, "negative?",   0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "(($r).num < 0)" },
  { TY_RATIONAL, "negative?",   0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  /* Numeric predicates: a Rational is a finite, non-Integer real (#2562) */
  { TY_RATIONAL, "finite?",     0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), TRUE)" },
  { TY_RATIONAL, "finite?",     0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_RATIONAL, "real?",       0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), TRUE)" },
  { TY_RATIONAL, "real?",       0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_RATIONAL, "integer?",    0,   0, BF_ANY, TY_BOOL,       BOPE_TEMPLATE, "((void)($r), FALSE)" },
  { TY_RATIONAL, "integer?",    0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_RATIONAL, "infinite?",   0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE, "((void)($r), sp_oint_nil())" },
  { TY_RATIONAL, "infinite?",   0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  { TY_RATIONAL, "nonzero?",    0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; _t$t.num != 0 ? sp_box_rational(_t$t) : sp_box_nil(); })" },
  { TY_RATIONAL, "nonzero?",    0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  /* Complex/real-projection methods on a real Rational (#2561) */
  { TY_RATIONAL, "real",        0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "$r" },
  { TY_RATIONAL, "real",        0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "conjugate",   0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "$r" },
  { TY_RATIONAL, "conjugate",   0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "conj",        0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "$r" },
  { TY_RATIONAL, "conj",        0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "imaginary",   0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE, "((void)($r), (sp_int)0)" },
  { TY_RATIONAL, "imaginary",   0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  { TY_RATIONAL, "imag",        0,   0, BF_ANY, TY_INT,        BOPE_TEMPLATE, "((void)($r), (sp_int)0)" },
  { TY_RATIONAL, "imag",        0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  { TY_RATIONAL, "arg",         0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "(($r).num < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_RATIONAL, "arg",         0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_RATIONAL, "angle",       0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "(($r).num < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_RATIONAL, "angle",       0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_RATIONAL, "phase",       0,   0, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "(($r).num < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_RATIONAL, "phase",       0, 127, BF_ANY, TY_POLY,       BOPE_NONE },
  { TY_RATIONAL, "abs2",        0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "({ sp_Rational _t$t = $r; sp_rational_mul(_t$t, _t$t); })" },
  { TY_RATIONAL, "abs2",        0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "magnitude",   0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "sp_rational_abs($r)" },
  { TY_RATIONAL, "magnitude",   0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "to_c",        0,   0, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_from_q($r)" },
  { TY_RATIONAL, "to_c",        0, 127, BF_ANY, TY_COMPLEX,    BOPE_NONE },
  { TY_RATIONAL, "i",           0,   0, BF_ANY, TY_COMPLEX,    BOPE_TEMPLATE, "sp_complex_i_q($r)" },
  { TY_RATIONAL, "rectangular", 0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_PolyArray *_t$u = sp_PolyArray_new(); SP_GC_ROOT(_t$u);"
    " sp_PolyArray_push(_t$u, sp_box_rational(_t$t)); sp_PolyArray_push(_t$u, sp_box_int(0)); _t$u; })" },
  { TY_RATIONAL, "rectangular", 0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  { TY_RATIONAL, "rect",        0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_PolyArray *_t$u = sp_PolyArray_new(); SP_GC_ROOT(_t$u);"
    " sp_PolyArray_push(_t$u, sp_box_rational(_t$t)); sp_PolyArray_push(_t$u, sp_box_int(0)); _t$u; })" },
  { TY_RATIONAL, "rect",        0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  { TY_RATIONAL, "polar",       0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_PolyArray *_t$u = sp_PolyArray_new(); SP_GC_ROOT(_t$u);"
    " sp_PolyArray_push(_t$u, sp_box_rational(sp_rational_abs(_t$t)));"
    " sp_PolyArray_push(_t$u, _t$t.num < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0));"
    " _t$u; })" },
  { TY_RATIONAL, "polar",       0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  /* coerce(n): [n as Rational, self]; against a Float both convert to
     Float (#2568) */
  { TY_RATIONAL, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t);"
    " sp_PolyArray_push(_t$t, sp_box_rational(sp_rational_new($e0, 1)));"
    " sp_PolyArray_push(_t$t, sp_box_rational($r)); _t$t; })", BOP_K(TY_INT) },
  { TY_RATIONAL, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t);"
    " sp_PolyArray_push(_t$t, sp_box_rational($e0));"
    " sp_PolyArray_push(_t$t, sp_box_rational($r)); _t$t; })", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t);"
    " sp_PolyArray_push(_t$t, sp_box_float($e0));"
    " sp_PolyArray_push(_t$t, sp_box_float(sp_rational_to_f($r))); _t$t; })", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "coerce",      1,   1, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  /* % / modulo / remainder / divmod: exact against a Rational or Integer,
     in floats against a Float ([Integer quotient, Float remainder] for
     divmod, #2595) */
  { TY_RATIONAL, "%",         1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_mod($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "%",         1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_mod($r, sp_rational_new($e0, 1))", BOP_K(TY_INT) },
  /* (Numeric#% by a Float: x - y * x.div(y), sp_rat_fmod_f) */
  { TY_RATIONAL, "%",         1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "sp_rat_fmod_f(sp_rational_to_f($r), $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "%", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "%", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "modulo",    1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_mod($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "modulo",    1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_mod($r, sp_rational_new($e0, 1))", BOP_K(TY_INT) },
  { TY_RATIONAL, "modulo",    1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "sp_rat_fmod_f(sp_rational_to_f($r), $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "modulo", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "modulo", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "remainder", 1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_rem($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "remainder", 1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_rem($r, sp_rational_new($e0, 1))", BOP_K(TY_INT) },
  /* (a Float divisor answers the Rational itself where an infinite one has
     the other sign, so the answer is boxed: sp_poly_remainder) */
  { TY_RATIONAL, "remainder", 1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_poly_remainder(sp_box_rational($r), sp_box_float($f0))", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "remainder", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "remainder", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "divmod",    1, 1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_Rational _t$u = $e0; sp_int _t$v = sp_rational_idiv(_t$t, _t$u);"
    " sp_PolyArray *_t$w = sp_PolyArray_new(); SP_GC_ROOT(_t$w);"
    " sp_PolyArray_push(_t$w, sp_box_int(_t$v));"
    " sp_PolyArray_push(_t$w, sp_box_rational(sp_rational_mod(_t$t, _t$u))); _t$w; })", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "divmod",    1, 1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_Rational _t$u = sp_rational_new($e0, 1); sp_int _t$v = sp_rational_idiv(_t$t, _t$u);"
    " sp_PolyArray *_t$w = sp_PolyArray_new(); SP_GC_ROOT(_t$w);"
    " sp_PolyArray_push(_t$w, sp_box_int(_t$v));"
    " sp_PolyArray_push(_t$w, sp_box_rational(sp_rational_mod(_t$t, _t$u))); _t$w; })", BOP_K(TY_INT) },
  { TY_RATIONAL, "divmod",    1, 1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "sp_rat_divmod_f(sp_rational_to_f($r), $f0)", BOP_K(TY_FLOAT) },
  /* a Bignum, a boxed or a Complex divisor: the boxed tower's pair (a
     Complex's NoMethodError) */
  { TY_RATIONAL, "divmod",    1, 1, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_to_poly_array(sp_poly_divmod(sp_box_rational(_t$t), _t$u)); })",
    BOP_K(TY_POLY) | BOP_K(TY_BIGINT) | BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "divmod", 1, 1, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  /* ** computes in floats except against an Integer (CRuby; a negative
     base with a fractional exponent is a Complex: the Float-exponent row
     raises Math::DomainError through sp_float_pow, and the boxed
     Rational-exponent row returns the Complex) */
  /* a Rational exponent with denominator 1 is the exact power, any other a
     Float (CRuby's rational ** rational): which, only the run time knows */
  /* (the base's box is rooted before the exponent's box allocates: the two
     were unsequenced arguments, and a collection in the second freed the
     first) */
  { TY_RATIONAL, "**",        1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_Rational _t$u = $e0; sp_RbVal _t$v = sp_box_rational(_t$t); SP_GC_ROOT_RBVAL(_t$v);"
    " sp_poly_pow(_t$v, sp_box_rational(_t$u)); })", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "**",        1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_pow($r, (sp_int)($e0))", BOP_K(TY_INT) },
  { TY_RATIONAL, "**",        1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "sp_float_pow(sp_rational_to_f($r), $f0)", BOP_K(TY_FLOAT) },
  /* (a Complex exponent: CRuby's coerce, Complex(r, 0) ** e) */
  { TY_RATIONAL, "**",        1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_pow_c(sp_complex_from_q($r), $e0)", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "**", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "**", 1, 1, BF_ANY, TY_FLOAT, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "-@",          0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "sp_rational_neg($r)" },
  { TY_RATIONAL, "-@",          0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "+@",          0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "$r" },
  { TY_RATIONAL, "+@",          0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  { TY_RATIONAL, "abs",         0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "sp_rational_abs($r)" },
  { TY_RATIONAL, "abs",         0, 127, BF_ANY, TY_RATIONAL,   BOPE_NONE },
  /* arithmetic: against a Complex in floats (see emit_complex_coerce);
     against a Rational or an Integer exact; against a Float self converts
     to Float. A poly operand (a Rational out of a poly array, say) is not
     modeled and falls through to the generic path. */
  { TY_RATIONAL, "+",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_add(sp_complex_from_q($r), $e0)", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "+",   1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "(sp_rational_to_f($r) + $e0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "+",   1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_add($r, $q0)", RAT_IR },
  { TY_RATIONAL, "+", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "+", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "-",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_sub(sp_complex_from_q($r), $e0)", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "-",   1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "(sp_rational_to_f($r) - $e0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "-",   1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_sub($r, $q0)", RAT_IR },
  { TY_RATIONAL, "-", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "-", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "*",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_qmul($r, $e0)", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "*",   1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "(sp_rational_to_f($r) * $e0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "*",   1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_mul($r, $q0)", RAT_IR },
  { TY_RATIONAL, "*", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "*", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "/",   1, 1, BF_ANY, TY_COMPLEX, BOPE_TEMPLATE, "sp_complex_div(sp_complex_from_q($r), $e0)", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "/",   1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "(sp_rational_to_f($r) / $e0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "/",   1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_div($r, $q0)", RAT_IR },
  { TY_RATIONAL, "/", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "/", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  { TY_RATIONAL, "quo", 1, 1, BF_ANY, TY_FLOAT, BOPE_TEMPLATE, "(sp_rational_to_f($r) / $e0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "quo", 1, 1, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE, "sp_rational_div($r, $q0)", RAT_IR },
  { TY_RATIONAL, "quo", 1, 1, BF_ANY, TY_POLY, BOPE_NONE, NULL, BOP_K(TY_POLY) },
  { TY_RATIONAL, "quo", 1, 1, BF_ANY, TY_RATIONAL, BOPE_NONE, NULL, RAT_NOT_POLY },
  /* fdiv: float division whatever the operand; div: floor division to an
     Integer (Numeric#div) */
  /* fdiv(Complex) takes the quotient's Float, raising RangeError for a
     nonzero imaginary part. */
  { TY_RATIONAL, "fdiv",        1,   1, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE,
    "sp_complex_to_f(sp_complex_div(sp_complex_from_q($r), $e0))", BOP_K(TY_COMPLEX) },
  /* by an exact number, the exact quotient rounded once (nurat_fdiv) */
  { TY_RATIONAL, "fdiv",        1,   1, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "sp_rational_fdiv_q($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "fdiv",        1,   1, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "sp_rational_fdiv_q($r, sp_rational_new($i0, 1))", BOP_K(TY_INT) },
  /* a zero divisor of either sign divides by 0.0, as Rational#fdiv does (the
     quotient's sign is the receiver's): -0.0 + 0.0 is 0.0 */
  { TY_RATIONAL, "fdiv",        1,   1, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "(sp_rational_to_f($r) / (($f0) + SP_FLT(0.0)))", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "fdiv",        1,   1, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_fdiv(sp_box_rational(_t$t), _t$u); })", BOP_K(TY_POLY) | BOP_K(TY_BIGINT) },
  { TY_RATIONAL, "fdiv",        0, 127, BF_ANY, TY_FLOAT,      BOPE_NONE },
  { TY_RATIONAL, "div",         1,   1, BF_ANY, TY_INT,        BOPE_TEMPLATE, "sp_float_div_i(sp_rational_to_f($r), $e0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "div",         1,   1, BF_ANY, TY_INT,        BOPE_TEMPLATE, "sp_rational_idiv($r, $q0)", RAT_IR },
  { TY_RATIONAL, "div",         0, 127, BF_ANY, TY_INT,        BOPE_NONE },
  /* comparisons: against a Float by float value (coercing the Float to a
     Rational truncates it, 1.5 -> 1/1, and compares wrong) */
  { TY_RATIONAL, "<",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) < $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "<",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_cmp($r, $q0) < 0)", RAT_IR },
  { TY_RATIONAL, "<", 1, 1, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_RATIONAL, ">",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) > $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, ">",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_cmp($r, $q0) > 0)", RAT_IR },
  { TY_RATIONAL, ">", 1, 1, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_RATIONAL, "<=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) <= $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "<=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_cmp($r, $q0) <= 0)", RAT_IR },
  { TY_RATIONAL, "<=", 1, 1, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_RATIONAL, ">=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) >= $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, ">=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_cmp($r, $q0) >= 0)", RAT_IR },
  { TY_RATIONAL, ">=", 1, 1, BF_ANY, TY_BOOL, BOPE_NONE },
  /* (by a Float: the operator arm, nil for a NaN) */
  { TY_RATIONAL, "<=>", 1, 1, BF_ANY, TY_INT, BOPE_TEMPLATE, "$[sp_rational_cmp($r, $q0)$]", RAT_IR },  /* never nil: lifted where an oint is wanted */
  { TY_RATIONAL, "<=>", 1, 1, BF_ANY, TY_INT, BOPE_NONE },
  /* == / != / === (=== is value equality for a Numeric, #2564). A numeric
     operand compares by value. A poly one is not a non-numeric one: at run
     time it is very often the Rational that came out of an Array, so the
     runtime compares (#3382), and hands an object to its own ==
     (nurat_eqeq_p). Anything else is never == (#2572). */
  { TY_RATIONAL, "==",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) == $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "==",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_eq($r, $q0))", RAT_IR },
  { TY_RATIONAL, "==",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_eq(sp_box_rational(_t$t), _t$u); })",
    BOP_K(TY_POLY) | BOP_K(TY_UNKNOWN) },
  { TY_RATIONAL, "==",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(({ sp_Rational _t$u = $r; sp_Complex _t$t = $c0; sp_rational_eq_complex(_t$u, _t$t); }))", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "==",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, 
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_eq(sp_box_rational(_t$t), _t$u); })" },
  { TY_RATIONAL, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) == $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_eq($r, $q0))", RAT_IR },
  { TY_RATIONAL, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_eq(sp_box_rational(_t$t), _t$u); })",
    BOP_K(TY_POLY) | BOP_K(TY_UNKNOWN) },
  { TY_RATIONAL, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(({ sp_Rational _t$u = $r; sp_Complex _t$t = $c0; sp_rational_eq_complex(_t$u, _t$t); }))", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, 
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_poly_eq(sp_box_rational(_t$t), _t$u); })" },
  { TY_RATIONAL, "!=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_rational_to_f($r) != $f0)", BOP_K(TY_FLOAT) },
  { TY_RATIONAL, "!=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(!sp_rational_eq($r, $q0))", RAT_IR },
  { TY_RATIONAL, "!=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); !sp_poly_eq(sp_box_rational(_t$t), _t$u); })",
    BOP_K(TY_POLY) | BOP_K(TY_UNKNOWN) },
  { TY_RATIONAL, "!=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(!({ sp_Rational _t$u = $r; sp_Complex _t$t = $c0; sp_rational_eq_complex(_t$u, _t$t); }))", BOP_K(TY_COMPLEX) },
  { TY_RATIONAL, "!=",  1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, 
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); !sp_poly_eq(sp_box_rational(_t$t), _t$u); })" },
  /* Comparable#between? / #clamp via <=> (#2563): clamp between two
     Rationals answers the receiver or a bound; with another bound the
     applied bound keeps its own class (#3233) */
  { TY_RATIONAL, "between?", 2, 2, BF_ANY, TY_BOOL, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; (sp_rational_cmp(_t$t, $q0) >= 0 && sp_rational_cmp(_t$t, $q1) <= 0); })", RAT_IR, RAT_IR },
  { TY_RATIONAL, "between?", 2, 2, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_RATIONAL, "clamp",    2, 2, BF_ANY, TY_RATIONAL, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_Rational _t$u = $e0; sp_Rational _t$v = $e1;"
    " sp_rational_cmp(_t$t, _t$u) < 0 ? _t$u : (sp_rational_cmp(_t$t, _t$v) > 0 ? _t$v : _t$t); })",
    BOP_K(TY_RATIONAL), BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "clamp",    2, 2, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "({ sp_Rational _t$t = $r; sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_RbVal _t$v = $b1; SP_GC_ROOT_RBVAL(_t$v);"
    " sp_num_clamp(sp_box_rational(_t$t), _t$u, _t$v); })" },
  /* eql? / equal? on the unboxed value: component equality against a
     Rational; eql? asks a poly operand at run time whether it IS a
     Rational (Rational(1,1).eql?(1) is false, #3382); constant false
     otherwise */
  { TY_RATIONAL, "eql?",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_rational_eq($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "eql?",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE,
    "({ sp_Rational _t$u = $r; sp_RbVal _t$t = $b0; SP_GC_ROOT_RBVAL(_t$t); sp_poly_is_rational(_t$t) && sp_poly_eq(sp_box_rational(_t$u), _t$t); })",
    BOP_K(TY_POLY) | BOP_K(TY_UNKNOWN) },
  { TY_RATIONAL, "eql?",   1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_RATIONAL, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_rational_eq($r, $e0)", BOP_K(TY_RATIONAL) },
  { TY_RATIONAL, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), 0)" },
#undef RAT_NOT_POLY
#undef RAT_IR

  /* Range copies carry their own frozen state, even though their endpoints
     remain value fields. Zero is the frozen state of a fresh constructor.
     Stage 1 sits at the Object freeze/copy protocol, before its identity arm. */
  { TY_RANGE, "to_h", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_poly_to_h_m(sp_box_range($r))", 0, 0, 0, 1 },   /* {} or a TypeError: no Integer is a pair */
  { TY_RANGE, "bsearch", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_range_bsearch_enum(sp_box_range($r))", 0, 0, 0, 1 },
  { TY_RANGE, "frozen?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "!($r).unfrozen", 0, 0, 0, 1 },
  { TY_RANGE, "dup", 0, 0, BF_ANY, TY_RANGE, BOPE_TEMPLATE, "({ sp_Range _t$t = $r; _t$t.unfrozen = 1; _t$t; })", 0, 0, 0, 1 },
  { TY_RANGE, "clone", 0, 0, BF_ANY, TY_RANGE, BOPE_TEMPLATE, "$r", 0, 0, BOPF_KEYWORDS, 1 },
  { TY_RANGE, "clone", 1, 1, BF_ANY, TY_RANGE, BOPE_RANGE_CLONE, NULL, 0, 0, BOPF_KEYWORDS, 1 },
  { TY_RANGE, "freeze", 0, 0, BF_ANY, TY_RANGE, BOPE_RANGE_FREEZE, NULL, 0, 0, 0, 1 },

  /* a Range of Times: its ends and membership compare the Times; anything that iterates raises CRuby's TypeError */
  { TY_TIME_RANGE, "begin", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_trange_begin_v($r)", 0 },
  { TY_TIME_RANGE, "end", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_trange_end_v($r)", 0 },
  { TY_TIME_RANGE, "first", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_trange_first_v($r)", 0 },
  { TY_TIME_RANGE, "last", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_trange_last_v($r)", 0 },
  { TY_TIME_RANGE, "min", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_trange_min_v($r)", 0 },
  { TY_TIME_RANGE, "max", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_trange_max_v($r)", 0 },
  { TY_TIME_RANGE, "min", 0, 0, BF_REQUIRED, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  { TY_TIME_RANGE, "max", 0, 0, BF_REQUIRED, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  { TY_TIME_RANGE, "each", 0, 0, BF_REQUIRED, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  /* min(n) / max(n) take the first or last n elements, which iterates */
  { TY_TIME_RANGE, "min", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); (void)($e0); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  { TY_TIME_RANGE, "max", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); (void)($e0); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  { TY_TIME_RANGE, "sum", 0, 0, BF_REQUIRED, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  { TY_TIME_RANGE, "exclude_end?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_bool)($r)->excl", 0 },
  { TY_TIME_RANGE, "cover?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_cover(_t$T, $e0); })", BOP_K(TY_TIME) },
  { TY_TIME_RANGE, "cover?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_cover_range(_t$T, $e0); })", BOP_K(TY_TIME_RANGE) },
  { TY_TIME_RANGE, "cover?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_trange_cover_any(_t$T, _a$T); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "cover?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "include?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_cover(_t$T, $e0); })", BOP_K(TY_TIME) },
  { TY_TIME_RANGE, "include?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_trange_cover_poly(_t$T, _a$T); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "include?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "member?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_cover(_t$T, $e0); })", BOP_K(TY_TIME) },
  { TY_TIME_RANGE, "member?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_trange_cover_poly(_t$T, _a$T); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "member?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_cover(_t$T, $e0); })", BOP_K(TY_TIME) },
  { TY_TIME_RANGE, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_trange_cover_poly(_t$T, _a$T); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_eq(_t$T, $e0); })", BOP_K(TY_TIME_RANGE) },
  { TY_TIME_RANGE, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(_a$T.tag == SP_TAG_OBJ && _a$T.cls_id == SP_BUILTIN_TIME_RANGE && sp_trange_eq(_t$T, (sp_TimeRange *)_a$T.v.p)); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_eq(_t$T, $e0); })", BOP_K(TY_TIME_RANGE) },
  { TY_TIME_RANGE, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(_a$T.tag == SP_TAG_OBJ && _a$T.cls_id == SP_BUILTIN_TIME_RANGE && sp_trange_eq(_t$T, (sp_TimeRange *)_a$T.v.p)); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); (sp_bool)(_t$T == $e0); })", BOP_K(TY_TIME_RANGE) },
  { TY_TIME_RANGE, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(_a$T.tag == SP_TAG_OBJ && _a$T.v.p == (void *)_t$T); })", BOP_K(TY_POLY) },
  { TY_TIME_RANGE, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_TIME_RANGE, "overlap?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_overlap(_t$T, $e0); })", BOP_K(TY_TIME_RANGE) },
  { TY_TIME_RANGE, "overlap?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_trange_overlap_poly(_t$T, _a$T); })", 0 },
  { TY_TIME_RANGE, "step", 1, 1, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_trange_step_enum(_t$T, $b0); })", BOP_K(TY_INT) | BOP_K(TY_FLOAT) },
  { TY_TIME_RANGE, "step", 1, 1, BF_REQUIRED, TY_TIME_RANGE, BOPE_NONE },  /* with a block: the receiver, as CRuby; codegen_iter walks it */
  { TY_TIME_RANGE, "to_s", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_trange_to_s($r)", 0 },
  { TY_TIME_RANGE, "inspect", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_trange_inspect($r)", 0 },
  { TY_TIME_RANGE, "hash", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "sp_trange_hash($r)", 0 },
  { TY_TIME_RANGE, "class", 0, 0, BF_ANY, TY_CLASS, BOPE_CLASS_VALUE, "Range" },
  { TY_TIME_RANGE, "frozen?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_bool)!($r)->unfrozen", 0 },
  { TY_TIME_RANGE, "dup", 0, 0, BF_ANY, TY_TIME_RANGE, BOPE_TEMPLATE, "sp_trange_copy($r, 0)", 0 },
  { TY_TIME_RANGE, "clone", 0, 0, BF_ANY, TY_TIME_RANGE, BOPE_TEMPLATE, "sp_trange_copy($r, 1)", 0, 0, BOPF_KEYWORDS },
  { TY_TIME_RANGE, "itself", 0, 0, BF_ANY, TY_TIME_RANGE, BOPE_TEMPLATE, "$r", 0 },
  { TY_TIME_RANGE, "freeze", 0, 0, BF_ANY, TY_TIME_RANGE, BOPE_TEMPLATE, "({ sp_TimeRange *_t$T = $r; _t$T->unfrozen = 0; _t$T; })", 0 },
  { TY_TIME_RANGE, "to_a", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_trange_to_a($r)", 0 },
  { TY_TIME_RANGE, "entries", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_trange_to_a($r)", 0 },
  { TY_TIME_RANGE, "count", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_trange_count($r)", 0 },
  { TY_TIME_RANGE, "size", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  { TY_TIME_RANGE, "sum", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_trange_iterate_raise(); sp_box_nil(); })", 0 },
  /* a Range of the program's objects: its ends and membership compare through the class's <=>; it is walked by the class's succ (to_a) */
  { TY_OBJ_RANGE, "begin", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "($r)->first", 0 },
  { TY_OBJ_RANGE, "end", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "($r)->last", 0 },
  { TY_OBJ_RANGE, "first", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_orange_first($r)", 0 },
  { TY_OBJ_RANGE, "last", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_orange_last($r)", 0 },
  { TY_OBJ_RANGE, "min", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_orange_min($r)", 0 },
  { TY_OBJ_RANGE, "max", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "sp_orange_max($r)", 0 },
  { TY_OBJ_RANGE, "overlap?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_orange_overlap_v(sp_box_obj(_t$T, SP_BUILTIN_OBJ_RANGE), _a$T); })", 0 },
  { TY_OBJ_RANGE, "exclude_end?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_bool)($r)->excl", 0 },
  { TY_OBJ_RANGE, "cover?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_orange_cover(_t$T, _a$T); })", 0 },
  { TY_OBJ_RANGE, "include?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_orange_include(_t$T, _a$T); })", 0 },
  { TY_OBJ_RANGE, "member?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_orange_include(_t$T, _a$T); })", 0 },
  { TY_OBJ_RANGE, "===", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(!(_a$T.tag == SP_TAG_OBJ && _a$T.cls_id == SP_BUILTIN_OBJ_RANGE) && sp_orange_cover(_t$T, _a$T)); })", 0 },
  { TY_OBJ_RANGE, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_orange_eq(_t$T, $e0); })", BOP_K(TY_OBJ_RANGE) },
  { TY_OBJ_RANGE, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(_a$T.tag == SP_TAG_OBJ && _a$T.cls_id == SP_BUILTIN_OBJ_RANGE && sp_orange_eq(_t$T, (sp_ObjRange *)_a$T.v.p)); })", BOP_K(TY_POLY) },
  { TY_OBJ_RANGE, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_OBJ_RANGE, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_orange_eql(_t$T, $e0); })", BOP_K(TY_OBJ_RANGE) },
  { TY_OBJ_RANGE, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(_a$T.tag == SP_TAG_OBJ && _a$T.cls_id == SP_BUILTIN_OBJ_RANGE && sp_orange_eql(_t$T, (sp_ObjRange *)_a$T.v.p)); })", BOP_K(TY_POLY) },
  { TY_OBJ_RANGE, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_OBJ_RANGE, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; (sp_bool)(_a$T.tag == SP_TAG_OBJ && _a$T.v.p == (void *)_t$T); })", 0 },
  { TY_OBJ_RANGE, "to_s", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_orange_to_s($r)", 0 },
  { TY_OBJ_RANGE, "inspect", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_orange_inspect($r)", 0 },
  { TY_OBJ_RANGE, "hash", 0, 0, BF_ANY, TY_INT, BOPE_TEMPLATE, "sp_orange_hash($r)", 0 },
  { TY_OBJ_RANGE, "class", 0, 0, BF_ANY, TY_CLASS, BOPE_CLASS_VALUE, "Range" },
  { TY_OBJ_RANGE, "frozen?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "(sp_bool)!($r)->unfrozen", 0 },
  { TY_OBJ_RANGE, "dup", 0, 0, BF_ANY, TY_OBJ_RANGE, BOPE_TEMPLATE, "sp_orange_copy($r, 0)", 0 },
  { TY_OBJ_RANGE, "clone", 0, 0, BF_ANY, TY_OBJ_RANGE, BOPE_TEMPLATE, "sp_orange_copy($r, 1)", 0, 0, BOPF_KEYWORDS },
  { TY_OBJ_RANGE, "itself", 0, 0, BF_ANY, TY_OBJ_RANGE, BOPE_TEMPLATE, "$r", 0 },
  { TY_OBJ_RANGE, "each", 0, 0, BF_REQUIRED, TY_OBJ_RANGE, BOPE_NONE },  /* the receiver, as CRuby; codegen_iter walks it */
  /* without a block, the Enumerator over the members, an endless Range's
     walked by succ as it is read (sp_orange_each_enum) */
  { TY_OBJ_RANGE, "each", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_orange_each_enum(sp_box_obj($r, SP_BUILTIN_OBJ_RANGE), SPL(\"each\"))", 0 },
  { TY_OBJ_RANGE, "each_entry", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_orange_each_enum(sp_box_obj($r, SP_BUILTIN_OBJ_RANGE), SPL(\"each_entry\"))", 0 },
  { TY_OBJ_RANGE, "step", 1, 1, BF_REQUIRED, TY_OBJ_RANGE, BOPE_NONE },  /* the receiver too; codegen_iter walks it by the begin's + */
  /* without a block: the members by the same walk, as an Enumerator */
  { TY_OBJ_RANGE, "step", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_orange_send(_t$T, \"step\", 1, _a$T); })", 0 },
  { TY_OBJ_RANGE, "%", 1, 1, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_RbVal _a$T = $b0; sp_orange_send(_t$T, \"%\", 1, _a$T); })", 0 },
  { TY_OBJ_RANGE, "first", 1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_orange_first_n(_t$T, $i0); })", 0 },
  { TY_OBJ_RANGE, "take", 1, 1, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_orange_take(_t$T, $i0); })", 0 },
  { TY_OBJ_RANGE, "to_a", 0, 0, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_orange_to_a($r)", 0 },
  { TY_OBJ_RANGE, "entries", 0, 0, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_orange_to_a($r)", 0 },
  /* Range#size counts no members of a non-numeric Range: nil, or the
     TypeError of a beginless one; count walks them */
  { TY_OBJ_RANGE, "size", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; if (_t$T->first.tag == SP_TAG_NIL) sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\"); sp_box_nil(); })", 0 },
  { TY_OBJ_RANGE, "minmax", 0, 0, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; SP_GC_ROOT(_t$T); sp_PolyArray *_r$T = sp_PolyArray_new(); SP_GC_ROOT(_r$T); sp_PolyArray_push(_r$T, sp_orange_min(_t$T)); sp_PolyArray_push(_r$T, sp_orange_max(_t$T)); _r$T; })", 0 },
  { TY_OBJ_RANGE, "count", 0, 0, BF_NONE, TY_INT, BOPE_TEMPLATE, "(sp_int)sp_orange_to_a($r)->len", 0 },
  { TY_OBJ_RANGE, "freeze", 0, 0, BF_ANY, TY_OBJ_RANGE, BOPE_TEMPLATE, "({ sp_ObjRange *_t$T = $r; _t$T->unfrozen = 0; _t$T; })", 0 },
  /* ENV. Its calls are emitted by the name-matched arms still (BOPE_NONE);
     these rows type the ones a rule for any typed receiver would answer
     first. ENV cannot be copied or frozen: each raises TypeError. */
  { TY_ENV, "dup", 0, 0, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_ENV, "clone", 0, 0, BF_ANY, TY_POLY, BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_ENV, "freeze", 0, 0, BF_ANY, TY_POLY, BOPE_NONE },
  /* ENV is one object: it is equal to itself and to nothing else (a value of
     another kind is never ENV) */
  { TY_ENV, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)1)", BOP_K(TY_ENV) },
  { TY_ENV, "equal?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_ENV, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)1)", BOP_K(TY_ENV) },
  { TY_ENV, "==", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_ENV, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)1)", BOP_K(TY_ENV) },
  { TY_ENV, "eql?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", 0 },
  { TY_ENV, "!=", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)", BOP_K(TY_ENV) },
  { TY_ENV, "!=", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)1)", 0 },
  { TY_ENV, "nil?", 0, 0, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void)($r), (sp_bool)0)", 0 },
  { TY_ENV, "itself", 0, 0, BF_ANY, TY_ENV, BOPE_TEMPLATE, "$r", 0 },
  { TY_ENV, "values_at", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY_ARRAY, BOPE_ENV_VALUES_AT, NULL, 0, 0, BOPF_ARGV },
  { TY_ENV, "[]",     1, 1, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "delete", 1, 1, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "fetch",  1, 1, BF_NONE,     TY_UNKNOWN, BOPE_NONE },
  { TY_ENV, "fetch",  1, 1, BF_REQUIRED, TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "fetch",  2, 2, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "assoc",  1, 1, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "rassoc", 1, 1, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "key",    1, 1, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_ENV, "shift",  0, 0, BF_ANY,      TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  /* String range ("a".."e"): the endpoints answer natively (with a count,
     the materialized prefix); every traversal rides the element array
     (#3064). step(n) / %(n) is an Enumerator over every nth member (#3671).
     #size counts INTEGER elements, so it is nil here, as in CRuby. */
  { TY_STR_RANGE, "begin",        0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "($r).first", 0, 0, BOPF_MAY_NIL | BOPF_RET_HANDLE },
  { TY_STR_RANGE, "end",          0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "($r).last", 0, 0, BOPF_MAY_NIL | BOPF_RET_HANDLE },
  /* nil for an empty range, a raise for an open side, the members walked for an excluded end */
  { TY_STR_RANGE, "min",          0,   0, BF_NONE,     TY_STRING,      BOPE_TEMPLATE, "sp_srange_extreme_h($r, 0)", 0, 0, BOPF_MAY_NIL | BOPF_RET_HANDLE },
  { TY_STR_RANGE, "max",          0,   0, BF_NONE,     TY_STRING,      BOPE_TEMPLATE, "sp_srange_extreme_h($r, 1)", 0, 0, BOPF_MAY_NIL | BOPF_RET_HANDLE },
  /* [min, max] off the endpoints, max first as CRuby's range_minmax evaluates them */
  { TY_STR_RANGE, "minmax",       0,   0, BF_NONE,     TY_STR_ARRAY,   BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; SP_GC_ROOT_SRANGE(_t$T); sp_String *_t$t = sp_srange_extreme_h(_t$T, 1); SP_GC_ROOT(_t$t); sp_String *_t$u = sp_srange_extreme_h(_t$T, 0); SP_GC_ROOT(_t$u); sp_StrArray *_r$T = sp_StrArray_new(); SP_GC_ROOT(_r$T); sp_StrArray_push_e(_r$T, _t$u); sp_StrArray_push_e(_r$T, _t$t); _r$T; })", 0, 0, BOPF_ELEM_NIL },
  { TY_STR_RANGE, "to_s",         0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; sp_srange_to_s(_t$T); })" },
  { TY_STR_RANGE, "inspect",      0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; sp_srange_inspect(_t$T); })" },
  { TY_STR_RANGE, "first",        0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_srange_need_end($r, 0).first", 0, 0, BOPF_RET_HANDLE },
  { TY_STR_RANGE, "last",         0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_srange_need_end($r, 1).last", 0, 0, BOPF_RET_HANDLE },
  { TY_STR_RANGE, "min",          1,   1, BF_NONE, TY_STR_ARRAY,   BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; sp_StrArray *_t$t = sp_srange_to_a(_t$T); SP_GC_ROOT(_t$t); sp_int _t$u = $i0; if (_t$u < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\"); sp_StrArray_slice(_t$t, 0, _t$u); })", 0 },  /* the n smallest or largest members (#3665) */
  { TY_STR_RANGE, "max",          1,   1, BF_NONE, TY_STR_ARRAY,   BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; sp_StrArray *_t$t = sp_srange_to_a(_t$T); SP_GC_ROOT(_t$t); sp_int _t$u = $i0; if (_t$u < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\"); sp_StrArray_reverse_bang(_t$t); sp_StrArray_slice(_t$t, 0, _t$u); })", 0 },
  { TY_STR_RANGE, "exclude_end?", 0,   0, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; (sp_bool)_t$T.excl; })", 0 },
  { TY_STR_RANGE, "overlap?",     1,   1, BF_NONE, TY_BOOL,        BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; sp_RbVal _a$T = $b0; sp_srange_overlap_v(_t$T, _a$T); })", 0 },  /* CRuby's range_overlap over String ends */
  { TY_STR_RANGE, "bsearch",      0,   0, BF_ANY,      TY_POLY,    BOPE_TEMPLATE, "({ sp_StrRange _t$T = $r; sp_raise_cls(\"TypeError\", _t$T.first ? \"can't do binary search for String\" : \"can't do binary search for NilClass\"); sp_box_nil(); })", 0 },  /* only a numeric Range searches; CRuby names the begin's class */
  { TY_STR_RANGE, "class",        0,   0, BF_ANY,  TY_CLASS,       BOPE_CLASS_VALUE, "Range" },
  { TY_STR_RANGE, "frozen?",      0,   0, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "!($r).unfrozen", 0, 0, 0, 1 },
  { TY_STR_RANGE, "freeze",       0,   0, BF_ANY,  TY_STR_RANGE,   BOPE_RANGE_FREEZE, NULL, 0, 0, 0, 1 },
  { TY_STR_RANGE, "itself",       0,   0, BF_ANY,  TY_STR_RANGE,   BOPE_TEMPLATE, "$r", 0 },
  { TY_STR_RANGE, "dup",          0,   0, BF_ANY,  TY_STR_RANGE,   BOPE_TEMPLATE, "({ sp_StrRange _t$t = $r; _t$t.unfrozen = 1; _t$t; })", 0, 0, 0, 1 },
  { TY_STR_RANGE, "clone",        0,   0, BF_ANY,  TY_STR_RANGE,   BOPE_TEMPLATE, "$r", 0, 0, BOPF_KEYWORDS, 1 },
  { TY_STR_RANGE, "clone",        1,   1, BF_ANY,  TY_STR_RANGE, BOPE_RANGE_CLONE, NULL, 0, 0, BOPF_KEYWORDS, 1 },
  { TY_STR_RANGE, "begin",        1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "end",          1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "min",          1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "max",          1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "to_s",         1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "inspect",      1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  /* the first n members stop at n, so an endless range answers (first and take with an Integer count) */
  { TY_STR_RANGE, "first",        1,   1, BF_ANY,      TY_STR_ARRAY,   BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_int _t$u = $i0; sp_srange_first_n(_t$y, _t$u, 0); })", BOP_K(TY_INT) | BOP_K(TY_POLY) },
  { TY_STR_RANGE, "take",         1,   1, BF_ANY,      TY_STR_ARRAY,   BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_int _t$u = $i0; sp_srange_first_n(_t$y, _t$u, 1); })", BOP_K(TY_INT) | BOP_K(TY_POLY) },
  { TY_STR_RANGE, "first",        1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "take",         1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "last",         1, 127, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "cover?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "include?",     0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "member?",      0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "===",          0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "==",           0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "!=",           0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "eql?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "exclude_end?", 0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "frozen?",      0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "nil?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "is_a?",        0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "kind_of?",     0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "instance_of?", 0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "equal?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "respond_to?",  0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_STR_RANGE, "step",         0,   1, BF_REQUIRED, TY_STR_RANGE,   BOPE_NONE },  /* with a block: the receiver, as CRuby */
  { TY_STR_RANGE, "each",         0,   0, BF_REQUIRED, TY_STR_RANGE,   BOPE_NONE },  /* with a block: the receiver, as CRuby */
  { TY_STR_RANGE, "each",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_srange_each(sp_box_srange($r))" },
  { TY_STR_RANGE, "each_entry",   0,   0, BF_REQUIRED, TY_STR_RANGE,   BOPE_NONE },  /* with a block: the receiver, as CRuby */
  { TY_STR_RANGE, "each_entry",   0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_Enumerator *_t$t = sp_enum_size_nil(sp_Enumerator_new_from(sp_box_srange($r))); _t$t->meth = SPL(\"each_entry\"); _t$t; })" },
  { TY_STR_RANGE, "each_with_index", 0, 0, BF_NONE,    TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_srange_ewi(sp_box_srange($r))" },
  /* blockless, an Enumerator over the members that inspects as the Range */
  { TY_STR_RANGE, "map", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"map\")" },
  { TY_STR_RANGE, "collect", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"collect\")" },
  { TY_STR_RANGE, "flat_map", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"flat_map\")" },
  { TY_STR_RANGE, "collect_concat", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"collect_concat\")" },
  { TY_STR_RANGE, "select", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"select\")" },
  { TY_STR_RANGE, "filter", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"filter\")" },
  { TY_STR_RANGE, "filter_map", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"filter_map\")" },
  { TY_STR_RANGE, "find_all", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"find_all\")" },
  { TY_STR_RANGE, "reject", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"reject\")" },
  { TY_STR_RANGE, "find", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"find\")" },
  { TY_STR_RANGE, "detect", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"detect\")" },
  { TY_STR_RANGE, "group_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"group_by\")" },
  { TY_STR_RANGE, "partition", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"partition\")" },
  { TY_STR_RANGE, "min_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"min_by\")" },
  { TY_STR_RANGE, "max_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"max_by\")" },
  { TY_STR_RANGE, "minmax_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"minmax_by\")" },
  { TY_STR_RANGE, "sort_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"sort_by\")" },
  { TY_STR_RANGE, "take_while", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"take_while\")" },
  { TY_STR_RANGE, "drop_while", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"drop_while\")" },
  { TY_STR_RANGE, "reverse_each", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"reverse_each\")" },
  { TY_STR_RANGE, "cycle", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"cycle\")" },
  { TY_STR_RANGE, "cycle", 1, 1, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_enum_size_nil(sp_poly_cycle_arg(_t$y, $b0)); })" },
  { TY_STR_RANGE, "find_index", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_srange_enum_named(sp_box_srange($r), \"find_index\")" },
  { TY_STR_RANGE, "each_slice",   1,   1, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_int _t$u = $i0; sp_srange_regroup(_t$y, _t$u, 0); })" },
  { TY_STR_RANGE, "each_cons",    1,   1, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_int _t$u = $i0; sp_srange_regroup(_t$y, _t$u, 1); })" },
  /* the position, nil on a miss: an Integer that may be nil, as an Array's find_index answers */
  { TY_STR_RANGE, "find_index",   1,   1, BF_ANY,      BOPR_ARRAY_INDEX, BOPE_TEMPLATE, "$<({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_srange_find_index(_t$y, _t$u); })$>" },
  { TY_STR_RANGE, "step",         1,   1, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_srange_step_enum(_t$y, $b0, SPL(\"step\")); })" },
  { TY_STR_RANGE, "step",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_srange_stepped_enum(_t$y, 1, SPL(\"step\"), 0); })" },  /* no argument: a step of 1, labeled as written */
  { TY_STR_RANGE, "%",            1,   1, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_srange($r); SP_GC_ROOT_RBVAL(_t$y); sp_srange_step_enum(_t$y, $b0, SPL(\"%\")); })" },
  { TY_STR_RANGE, "class",        0, 127, BF_ANY,      TY_CLASS,       BOPE_NONE },
  { TY_STR_RANGE, "hash",         0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_STR_RANGE, "size",         0,   0, BF_ANY,      TY_NIL,         BOPE_TEMPLATE, "((void)($r), $<sp_oint_nil()$>)" },  /* nil: an sp_oint where the consumer takes one */
  { TY_STR_RANGE, "to_a",         0,   0, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "entries",      0,   0, BF_ANY,      TY_STR_ARRAY,   BOPE_NONE },
  { TY_STR_RANGE, "freeze",       0, 127, BF_ANY,      TY_STR_RANGE,   BOPE_NONE },
  { TY_STR_RANGE, "itself",       0, 127, BF_ANY,      TY_STR_RANGE,   BOPE_NONE },
  { TY_STR_RANGE, "dup",          0, 127, BF_ANY,      TY_STR_RANGE,   BOPE_NONE },
  { TY_STR_RANGE, "clone",        0, 127, BF_ANY,      TY_STR_RANGE,   BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },

  /* Float range (1.0..3.0): not iterable. minmax is the endpoints (#3690).
     The iterators raise "can't iterate from Float" at run time and type
     poly, which keeps the raise's boxed-nil slot valid and lets respond_to?
     report them present, as CRuby does. The endpoint readers and #size
     read the literal and stay in infer_range_call. */
  { TY_FLOAT_RANGE, "begin",        0,   0, BF_ANY,  TY_UNKNOWN,     BOPE_TEMPLATE, "sp_frange_begin_v($r)", 0, 0, BOPF_INFERRED },  /* the endpoint the literal wrote is typed in infer_range_call */
  { TY_FLOAT_RANGE, "first",        0,   0, BF_ANY,  TY_UNKNOWN,     BOPE_TEMPLATE, "sp_frange_first_v($r)", 0, 0, BOPF_INFERRED },  /* the endpoint the literal wrote is typed in infer_range_call */
  { TY_FLOAT_RANGE, "min",          0,   0, BF_ANY,  TY_UNKNOWN,     BOPE_TEMPLATE, "$<sp_frange_min_v($r)$>", 0, 0, BOPF_INFERRED },  /* the endpoint the literal wrote is typed in infer_range_call */
  { TY_FLOAT_RANGE, "min",          1,   1, BF_NONE, TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_minn_raise($r, $i0); sp_box_nil(); })", 0 },  /* min(n)/max(n) enumerate (#3665) */
  { TY_FLOAT_RANGE, "max",          1,   1, BF_NONE, TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_maxn_raise($r, $i0); sp_box_nil(); })", 0 },  /* min(n)/max(n) enumerate (#3665) */
  { TY_FLOAT_RANGE, "minmax",       0,   0, BF_NONE, TY_FLOAT_ARRAY, BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_ofloat _t$t = sp_frange_max_v(_t$T); sp_ofloat _t$u = sp_frange_min_v(_t$T); sp_FloatArray *_r$T = sp_FloatArray_new(); SP_GC_ROOT(_r$T); sp_FloatArray_push_nilable(_r$T, _t$u); sp_FloatArray_push_nilable(_r$T, _t$t); _r$T; })", 0 },  /* the endpoints (#3690): max first, as CRuby's range_minmax evaluates them, and nil for an empty range */
  { TY_FLOAT_RANGE, "cover?",       1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover_i(_t$T, $i0); })", BOP_K(TY_INT) },  /* an Integer compares exactly (#7505) */
  { TY_FLOAT_RANGE, "cover?",       1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover(_t$T, $f0); })", BOP_K(TY_FLOAT) },
  { TY_FLOAT_RANGE, "cover?",       1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_val(_t$T, _a$T); })", BOP_K(TY_POLY) | BOP_K(TY_RATIONAL) | BOP_K(TY_BIGINT) },
  /* a Range is covered by its ends (r_cover_range_p) */
  { TY_FLOAT_RANGE, "cover?",       1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover_rng(_t$T, $e0); })", BOP_K(TY_RANGE) },
  { TY_FLOAT_RANGE, "cover?",       1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover_frange(_t$T, $e0); })", BOP_K(TY_FLOAT_RANGE) },
  { TY_FLOAT_RANGE, "cover?",       1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", 0 },  /* an object by its <=> and #coerce; no other non-number is covered */
  { TY_FLOAT_RANGE, "include?",     1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover_i(_t$T, $i0); })", BOP_K(TY_INT) },  /* an Integer compares exactly (#7505) */
  { TY_FLOAT_RANGE, "include?",     1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover(_t$T, $f0); })", BOP_K(TY_FLOAT) },
  { TY_FLOAT_RANGE, "include?",     1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", BOP_K(TY_POLY) | BOP_K(TY_RATIONAL) | BOP_K(TY_BIGINT) },
  { TY_FLOAT_RANGE, "include?",     1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", 0 },  /* an object by its <=> and #coerce; no other non-number is covered */
  { TY_FLOAT_RANGE, "member?",      1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover_i(_t$T, $i0); })", BOP_K(TY_INT) },  /* an Integer compares exactly (#7505) */
  { TY_FLOAT_RANGE, "member?",      1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover(_t$T, $f0); })", BOP_K(TY_FLOAT) },
  { TY_FLOAT_RANGE, "member?",      1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", BOP_K(TY_POLY) | BOP_K(TY_RATIONAL) | BOP_K(TY_BIGINT) },
  { TY_FLOAT_RANGE, "member?",      1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", 0 },  /* an object by its <=> and #coerce; no other non-number is covered */
  { TY_FLOAT_RANGE, "===",          1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover_i(_t$T, $i0); })", BOP_K(TY_INT) },  /* an Integer compares exactly (#7505) */
  { TY_FLOAT_RANGE, "===",          1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_cover(_t$T, $f0); })", BOP_K(TY_FLOAT) },
  { TY_FLOAT_RANGE, "===",          1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", BOP_K(TY_POLY) | BOP_K(TY_RATIONAL) | BOP_K(TY_BIGINT) },
  { TY_FLOAT_RANGE, "===",          1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; sp_frange_cover_poly(_t$T, _a$T); })", 0 },  /* an object by its <=> and #coerce; no other non-number is covered */
  { TY_FLOAT_RANGE, "exclude_end?", 0,   0, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; (sp_bool)_t$T.excl; })", 0 },
  { TY_FLOAT_RANGE, "==",           1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_FloatRange _t$t = $e0; sp_frange_eq(_t$T, _t$t); })", BOP_K(TY_FLOAT_RANGE) },
  { TY_FLOAT_RANGE, "==",           1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "((void)($e0), 0)", 0 },
  { TY_FLOAT_RANGE, "eql?",         1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_FloatRange _t$t = $e0; sp_frange_eql(_t$T, _t$t); })", BOP_K(TY_FLOAT_RANGE) },
  { TY_FLOAT_RANGE, "eql?",         1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_Range _t$t = $e0; sp_range_frange_eql(_t$t, _t$T); })", BOP_K(TY_RANGE) },
  { TY_FLOAT_RANGE, "eql?",         1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_RbVal _a$T = $b0; _a$T.tag == SP_TAG_OBJ && _a$T.v.p && (_a$T.cls_id == SP_BUILTIN_FLOAT_RANGE ? sp_frange_eql(_t$T, *(sp_FloatRange *)_a$T.v.p) : _a$T.cls_id == SP_BUILTIN_RANGE && sp_range_frange_eql(*(sp_Range *)_a$T.v.p, _t$T)); })", BOP_K(TY_POLY) },
  { TY_FLOAT_RANGE, "eql?",         1,   1, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "((void)($e0), 0)", 0 },
  { TY_FLOAT_RANGE, "to_s",         0,   0, BF_ANY,  TY_STRING,      BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_inspect(_t$T); })", 0 },
  { TY_FLOAT_RANGE, "inspect",      0,   0, BF_ANY,  TY_STRING,      BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_frange_inspect(_t$T); })", 0 },
  /* (a boxed step: a value no number is the failed coerce, sp_poly_step_to_f) */
  { TY_FLOAT_RANGE, "step",         1,   1, BF_NONE, TY_FLOAT_ARRAY, BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_float _st$T = sp_poly_step_to_f($b0); sp_range_step_beg_chk(_t$T.omitted & SP_FRANGE_NO_BEGIN, 1); sp_FloatArray_from_step(_t$T.first, _t$T.last, _st$T, _t$T.excl); })", BOP_K(TY_POLY) },
  { TY_FLOAT_RANGE, "step",         1,   1, BF_NONE, TY_FLOAT_ARRAY, BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_float _st$T = $f0; sp_range_step_beg_chk(_t$T.omitted & SP_FRANGE_NO_BEGIN, 1); sp_FloatArray_from_step(_t$T.first, _t$T.last, _st$T, _t$T.excl); })", 0 },
  { TY_FLOAT_RANGE, "step",         0,   0, BF_NONE, TY_FLOAT_ARRAY, BOPE_TEMPLATE, "({ sp_FloatRange _t$T = $r; sp_float _st$T = SP_FLT(1.0); sp_range_step_beg_chk(_t$T.omitted & SP_FRANGE_NO_BEGIN, 1); sp_FloatArray_from_step(_t$T.first, _t$T.last, _st$T, _t$T.excl); })", 0 },  /* no argument: a step of 1 */
  { TY_FLOAT_RANGE, "class",        0,   0, BF_ANY,  TY_CLASS,       BOPE_CLASS_VALUE, "Range" },
  { TY_FLOAT_RANGE, "frozen?",      0,   0, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "!($r).unfrozen", 0, 0, 0, 1 },
  { TY_FLOAT_RANGE, "freeze",       0,   0, BF_ANY,  TY_FLOAT_RANGE, BOPE_RANGE_FREEZE, NULL, 0, 0, 0, 1 },
  { TY_FLOAT_RANGE, "itself",       0,   0, BF_ANY,  TY_FLOAT_RANGE, BOPE_TEMPLATE, "$r", 0 },
  { TY_FLOAT_RANGE, "dup",          0,   0, BF_ANY,  TY_FLOAT_RANGE, BOPE_TEMPLATE, "({ sp_FloatRange _t$t = $r; _t$t.unfrozen = 1; _t$t; })", 0, 0, 0, 1 },
  { TY_FLOAT_RANGE, "clone",        0,   0, BF_ANY,  TY_FLOAT_RANGE, BOPE_TEMPLATE, "$r", 0, 0, BOPF_KEYWORDS, 1 },
  { TY_FLOAT_RANGE, "clone",        1,   1, BF_ANY,  TY_FLOAT_RANGE, BOPE_RANGE_CLONE, NULL, 0, 0, BOPF_KEYWORDS, 1 },
  { TY_FLOAT_RANGE, "nil?",         0,   0, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "((void)($r), (sp_bool)0)", 0 },  /* a Range value is never nil */
  { TY_FLOAT_RANGE, "first",        1,   1, BF_ANY,  TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_count_raise($r, $b0, 0); sp_box_nil(); })", 0 },  /* the count is checked before the walk */
  { TY_FLOAT_RANGE, "first",        0, 127, BF_ANY,  TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })", 0 },  /* first(n)/last(n) iterate */
  { TY_FLOAT_RANGE, "last",         0,   0, BF_ANY,  TY_UNKNOWN,     BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })", 0, 0, BOPF_INFERRED },  /* the endpoint the literal wrote is typed in infer_range_call */
  { TY_FLOAT_RANGE, "last",         1, 127, BF_ANY,  TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })", 0 },  /* first(n)/last(n) iterate */
  { TY_FLOAT_RANGE, "cover?",           0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "include?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "member?",          0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "===",              0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "==",               0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "!=",               0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "eql?",             0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "exclude_end?",     0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "frozen?",          0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "nil?",             0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "is_a?",            0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "kind_of?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "instance_of?",     0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "equal?",           0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "respond_to?",      0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_FLOAT_RANGE, "to_s",             0, 127, BF_ANY,      TY_STRING,      BOPE_NONE },
  { TY_FLOAT_RANGE, "inspect",          0, 127, BF_ANY,      TY_STRING,      BOPE_NONE },
  /* (without a block the row above reads the two ends; with one it iterates, and raises -- boxed, as the
     other iterating rows answer: typed as the FloatArray, the Enumerable arm that runs `each` for it boxed
     each's nil as that array's pointer) */
  { TY_FLOAT_RANGE, "minmax",           0,   0, BF_REQUIRED, TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "step",             0, 127, BF_REQUIRED, TY_FLOAT_RANGE, BOPE_NONE },  /* with a block: the receiver, as CRuby */
  { TY_FLOAT_RANGE, "step",             0, 127, BF_ANY,      TY_FLOAT_ARRAY, BOPE_NONE },
  { TY_FLOAT_RANGE, "bsearch",          0, 127, BF_REQUIRED, TY_FLOAT,       BOPE_NONE },
  { TY_FLOAT_RANGE, "bsearch",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_range_bsearch_enum(sp_box_frange($r))" },
  { TY_FLOAT_RANGE, "class",            0, 127, BF_ANY,      TY_CLASS,       BOPE_NONE },
  { TY_FLOAT_RANGE, "freeze",           0, 127, BF_ANY,      TY_FLOAT_RANGE, BOPE_NONE },
  { TY_FLOAT_RANGE, "itself",           0, 127, BF_ANY,      TY_FLOAT_RANGE, BOPE_NONE },
  { TY_FLOAT_RANGE, "dup",              0, 127, BF_ANY,      TY_FLOAT_RANGE, BOPE_NONE },
  { TY_FLOAT_RANGE, "clone",            0, 127, BF_ANY,      TY_FLOAT_RANGE, BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  /* blockless, an Enumerator over the Range, which raises when it is walked */
  { TY_FLOAT_RANGE, "each", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"each\")" },
  { TY_FLOAT_RANGE, "map", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"map\")" },
  { TY_FLOAT_RANGE, "collect", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"collect\")" },
  { TY_FLOAT_RANGE, "flat_map", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"flat_map\")" },
  { TY_FLOAT_RANGE, "collect_concat", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"collect_concat\")" },
  { TY_FLOAT_RANGE, "select", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"select\")" },
  { TY_FLOAT_RANGE, "filter", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"filter\")" },
  { TY_FLOAT_RANGE, "filter_map", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"filter_map\")" },
  { TY_FLOAT_RANGE, "find_all", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"find_all\")" },
  { TY_FLOAT_RANGE, "reject", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"reject\")" },
  { TY_FLOAT_RANGE, "find", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"find\")" },
  { TY_FLOAT_RANGE, "detect", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"detect\")" },
  { TY_FLOAT_RANGE, "find_index", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"find_index\")" },
  { TY_FLOAT_RANGE, "group_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"group_by\")" },
  { TY_FLOAT_RANGE, "partition", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"partition\")" },
  { TY_FLOAT_RANGE, "min_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"min_by\")" },
  { TY_FLOAT_RANGE, "max_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"max_by\")" },
  { TY_FLOAT_RANGE, "minmax_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"minmax_by\")" },
  { TY_FLOAT_RANGE, "sort_by", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"sort_by\")" },
  { TY_FLOAT_RANGE, "take_while", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"take_while\")" },
  { TY_FLOAT_RANGE, "drop_while", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"drop_while\")" },
  { TY_FLOAT_RANGE, "each_with_index", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"each_with_index\")" },
  { TY_FLOAT_RANGE, "each_entry", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"each_entry\")" },
  { TY_FLOAT_RANGE, "reverse_each", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"reverse_each\")" },
  { TY_FLOAT_RANGE, "cycle", 0, 0, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "sp_frange_enum_named(sp_box_frange($r), \"cycle\")" },
  /* ...and with an argument */
  { TY_FLOAT_RANGE, "each_slice", 1, 1, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_frange($r); SP_GC_ROOT_RBVAL(_t$y); sp_frange_enum_arg(_t$y, SPL(\"each_slice\"), $b0); })" },
  { TY_FLOAT_RANGE, "each_cons", 1, 1, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_frange($r); SP_GC_ROOT_RBVAL(_t$y); sp_frange_enum_arg(_t$y, SPL(\"each_cons\"), $b0); })" },
  { TY_FLOAT_RANGE, "cycle", 1, 1, BF_NONE, TY_ENUMERATOR, BOPE_TEMPLATE, "({ sp_RbVal _t$y = sp_box_frange($r); SP_GC_ROOT_RBVAL(_t$y); sp_frange_enum_arg(_t$y, SPL(\"cycle\"), $b0); })" },
  { TY_FLOAT_RANGE, "chunk_while", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_raise_cls(\"ArgumentError\", \"tried to create Proc object without a block\"); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "slice_when", 0, 0, BF_NONE, TY_POLY, BOPE_TEMPLATE, "({ (void)($r); sp_raise_cls(\"ArgumentError\", \"tried to create Proc object without a block\"); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "each",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "each_entry",       0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "reverse_each",     0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 2); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "map",              0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "collect",          0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "select",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "filter",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "reject",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "to_a",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 1); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "to_h",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "entries",          0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 1); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "find",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "detect",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "find_index",       0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "count",            0,   0, BF_NONE,     TY_POLY,        BOPE_TEMPLATE, "sp_frange_count_v($r)" },  /* an open one counts Infinity */
  { TY_FLOAT_RANGE, "count",            0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "sum",              0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "sort",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "sort_by",          0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "min_by",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "max_by",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "reduce",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "inject",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "each_with_index",  0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "flat_map",         0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "collect_concat",   0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "any?",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "all?",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "none?",            0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "one?",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "take",             1,   1, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_frange_take_v($r, $b0)" },
  { TY_FLOAT_RANGE, "take",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "drop",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "take_while",       0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "drop_while",       0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "filter_map",       0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "partition",        0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "group_by",         0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "each_with_object", 0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "tally",            0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "find_all",         0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "zip",              0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "grep",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "grep_v",           0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "uniq",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "compact",          0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "reverse",          0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "minmax",           1, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "join",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "index",            0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "size",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "lazy",             0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "each_cons",        0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "each_slice",       0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "chunk",            0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "chunk_while",      0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },
  { TY_FLOAT_RANGE, "cycle",            0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_frange_iter_raise($r, 0); sp_box_nil(); })" },

  /* Enumerator. The block forms run over the materialized pairs or the
     lazy #next driver. Enumerator#+ and with_index with a block are typed
     by their operand and receiver in infer_call_inner. */
  { TY_ENUMERATOR, "next",            0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_Enumerator_next($r)", 0 },  /* StopIteration past the end */
  { TY_ENUMERATOR, "next",            0, 127, BF_ANY,      TY_POLY,        BOPE_NONE },
  { TY_ENUMERATOR, "peek",            0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_Enumerator_peek($r)", 0 },
  { TY_ENUMERATOR, "peek",            0, 127, BF_ANY,      TY_POLY,        BOPE_NONE },
  { TY_ENUMERATOR, "find",            0, 127, BF_REQUIRED, TY_POLY,        BOPE_NONE },  /* lazily via #next, nil on no match (#3236) */
  { TY_ENUMERATOR, "detect",          0, 127, BF_REQUIRED, TY_POLY,        BOPE_NONE },  /* lazily via #next, nil on no match (#3236) */
  { TY_ENUMERATOR, "take_while",      0, 127, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },  /* the same lazy driver (#3590) */
  { TY_ENUMERATOR, "to_enum",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum($r)", 0 },  /* a new Enumerator over the receiver's each */
  { TY_ENUMERATOR, "enum_for",        0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum($r)", 0 },
  { TY_ENUMERATOR, "include?",        1,   1, BF_NONE,     TY_BOOL,        BOPE_NONE },
  { TY_ENUMERATOR, "member?",         1,   1, BF_NONE,     TY_BOOL,        BOPE_NONE },
  { TY_ENUMERATOR, "find_index",      1,   1, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_ENUMERATOR, "next_values",     0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "sp_Enumerator_next_values($r)", 0 },
  { TY_ENUMERATOR, "next_values",     0, 127, BF_ANY,      TY_POLY_ARRAY,  BOPE_NONE },  /* #2482 */
  { TY_ENUMERATOR, "peek_values",     0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "sp_Enumerator_peek_values($r)", 0 },
  { TY_ENUMERATOR, "peek_values",     0, 127, BF_ANY,      TY_POLY_ARRAY,  BOPE_NONE },  /* #2482 */
  { TY_ENUMERATOR, "rewind",          0,   0, BF_ANY,      TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_Enumerator_rewind($r)", 0 },
  { TY_ENUMERATOR, "rewind",          0, 127, BF_ANY,      TY_ENUMERATOR,  BOPE_NONE },
  { TY_ENUMERATOR, "frozen?",         0,   0, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r)->frozen)", 0 },
  { TY_ENUMERATOR, "frozen?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_ENUMERATOR, "equal?",          1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) == ($e0))", BOP_K(TY_ENUMERATOR) },
  { TY_ENUMERATOR, "equal?",          1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_ENUMERATOR, "eql?",            1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "({ sp_Enumerator *_t$t = $r; sp_aseq_eq(_t$t, $e0); })", BOP_K(TY_ENUMERATOR) },
  { TY_ENUMERATOR, "eql?",            1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE },
  /* (two arithmetic sequences are equal by their begin, end, step and
     exclude_end?; any other Enumerator only to itself: sp_aseq_eq) */
  { TY_ENUMERATOR, "==",              1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "({ sp_Enumerator *_t$t = $r; sp_aseq_eq(_t$t, $e0); })", BOP_K(TY_ENUMERATOR) },
  { TY_ENUMERATOR, "==",              1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { TY_ENUMERATOR, "freeze",          0,   0, BF_ANY,      TY_ENUMERATOR,  BOPE_TEMPLATE, "({ sp_Enumerator *_t$t = $r; _t$t->frozen = TRUE; _t$t; })", 0 },
  { TY_ENUMERATOR, "freeze",          0, 127, BF_ANY,      TY_ENUMERATOR,  BOPE_NONE },
  { TY_ENUMERATOR, "itself",          0,   0, BF_ANY,      TY_ENUMERATOR,  BOPE_TEMPLATE, "$r", 0 },
  { TY_ENUMERATOR, "itself",          0, 127, BF_ANY,      TY_ENUMERATOR,  BOPE_NONE },
  { TY_ENUMERATOR, "feed",            1,   1, BF_ANY,      TY_NIL,         BOPE_TEMPLATE, "sp_Enumerator_feed($r, $b0)" },
  { TY_ENUMERATOR, "with_index",      0,   1, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },  /* over [element, index] pairs */
  { TY_ENUMERATOR, "each",            0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "$r", 0 },  /* a blockless #each is the Enumerator itself */
  { TY_ENUMERATOR, "each_with_index", 0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },  /* #2487 */
  { TY_ENUMERATOR, "each_index",      0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },  /* #2487 */
  { TY_ENUMERATOR, "size",            0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_Enumerator_size(sp_nil_recv_named($r, \"size\"))", 0 },
  { TY_ENUMERATOR, "size",            0, 127, BF_ANY,      TY_POLY,        BOPE_NONE },  /* nil, an Integer or a stored size */
  { TY_ENUMERATOR, "take",            1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "sp_Enumerator_take($r, $i0)" },
  /* bare `first` stops after one element (an infinite one answers); an arithmetic sequence answers its begin as written */
  { TY_ENUMERATOR, "first",           0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_enum_first($r)", 0 },
  { TY_ENUMERATOR, "first",           1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "sp_Enumerator_take($r, $i0)" },
  { TY_ENUMERATOR, "drop",            1,   1, BF_NONE,     TY_POLY_ARRAY,  BOPE_NONE },
  /* a blockless map or selecting call: an Enumerator over the receiver's each, as long as it, named by the call */
  { TY_ENUMERATOR, "reject",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"reject\"))", 0 },
  { TY_ENUMERATOR, "select",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"select\"))", 0 },
  { TY_ENUMERATOR, "filter",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"filter\"))", 0 },
  { TY_ENUMERATOR, "find_all",        0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"find_all\"))", 0 },
  { TY_ENUMERATOR, "map",             0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"map\"))", 0 },
  { TY_ENUMERATOR, "collect",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"collect\"))", 0 },
  { TY_ENUMERATOR, "sort_by",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"sort_by\"))", 0 },
  /* (a blockless search has no size: sp_enum_meth_sizeless) */
  { TY_ENUMERATOR, "find",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"find\"))", 0 },
  { TY_ENUMERATOR, "detect",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"detect\"))", 0 },
  { TY_ENUMERATOR, "find_index",     0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"find_index\"))", 0 },
  { TY_ENUMERATOR, "take_while",     0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"take_while\"))", 0 },
  { TY_ENUMERATOR, "drop_while",     0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"drop_while\"))", 0 },
  { TY_ENUMERATOR, "group_by",       0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"group_by\"))", 0 },
  { TY_ENUMERATOR, "partition",      0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"partition\"))", 0 },
  { TY_ENUMERATOR, "min_by",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"min_by\"))", 0 },
  { TY_ENUMERATOR, "max_by",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"max_by\"))", 0 },
  { TY_ENUMERATOR, "minmax_by",      0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"minmax_by\"))", 0 },
  { TY_ENUMERATOR, "flat_map",       0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"flat_map\"))", 0 },
  { TY_ENUMERATOR, "collect_concat", 0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"collect_concat\"))", 0 },
  { TY_ENUMERATOR, "each_entry",      0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"each_entry\"))", 0 },
  { TY_ENUMERATOR, "filter_map",     0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_TEMPLATE, "sp_enum_reenum_named($r, SPL(\"filter_map\"))", 0 },
  { TY_ENUMERATOR, "reject",          0,   0, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "select",          0,   0, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "filter",          0,   0, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "map",             0,   0, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "collect",         0,   0, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "sort_by",         0,   0, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "sum",             0,   1, BF_REQUIRED, TY_POLY,        BOPE_NONE },
  { TY_ENUMERATOR, "to_a",            0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "entries",         0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_NONE },
  { TY_ENUMERATOR, "dup",             0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "sp_Enumerator_dup_unfrozen($r)", 0 },
  { TY_ENUMERATOR, "clone",           0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "sp_Enumerator_clone($r)", 0, 0, BOPF_KEYWORDS },
  { TY_ENUMERATOR, "inspect",         0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_enum_inspect($r)" },
  /* Enumerator::ArithmeticSequence's own (a blockless step, sp_aseq_new):
     any other Enumerator raises NoMethodError, as it has none of them */
  { TY_ENUMERATOR, "begin",           0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_aseq_begin($r)", 0 },
  { TY_ENUMERATOR, "end",             0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_aseq_end($r)", 0 },
  { TY_ENUMERATOR, "step",            0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_aseq_step($r)", 0 },
  { TY_ENUMERATOR, "exclude_end?",    0,   0, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "sp_aseq_exclude_end($r)", 0 },
  { TY_ENUMERATOR, "last",            0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_aseq_last($r)", 0 },
  { TY_ENUMERATOR, "last",            1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "({ sp_Enumerator *_t$t = $r; SP_GC_ROOT(_t$t); sp_aseq_last_n(_t$t, $b0); })" },
  { TY_ENUMERATOR, "hash",            0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_aseq_hash($r)", 0 },
  { TY_ENUMERATOR, "to_s",            0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_enum_to_s($r)" },

  /* Time: the result kinds of the calls whose arms render more than the
     receiver (emitted in emit_value_recv_call). Time - Time and Time - poly
     are typed by the operand before the lookup; iso8601, httpdate and
     rfc2822 depend on the time feature, <=> on the operand. */
  /* a Time subclass instance's construction writing the Time it embeds
     (rewrite_array_subclass_new): a name no program writes */
  { TY_TIME, "__sp_time_set", 1, 1, BF_ANY, BOPR_SELF,   BOPE_TEMPLATE, "({ SP_TIME_TMP(_t$t) = $r; *_t$t = *($e0); _t$t; })", TY_UNKNOWN },
  { TY_TIME, "utc",        0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "gmtime",     0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "getutc",     0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "localtime",  0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "getlocal",   0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "+",         1,   1, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_add($r, (sp_float)($e0))", TY_UNKNOWN },
  { TY_TIME, "+",          0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "-",         1,   1, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_add($r, -(sp_float)($e0))", TY_UNKNOWN },
  { TY_TIME, "-",          0, 127, BF_ANY, TY_TIME,       BOPE_NONE },
  { TY_TIME, "clamp",      2,   2, BF_ANY, TY_TIME,       BOPE_NONE },  /* self or a bound */
  { TY_TIME, "clamp",      1,   1, BF_ANY, TY_TIME,       BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_time($r); SP_GC_ROOT_RBVAL(_t$t); sp_time_clamped(sp_poly_clamp_range_box(_t$t, $b0)); })", TY_UNKNOWN },
  { TY_TIME, "to_a",       0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_NONE },
  { TY_TIME, "to_r",      0,   0, BF_ANY, TY_RATIONAL,   BOPE_TEMPLATE, "({ SP_TIME_TMP(_t$t) = $r; sp_time_to_r_v(_t$t); })", TY_UNKNOWN },
  { TY_TIME, "floor",     0,   0, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_round_to($r, 0, 0)", TY_UNKNOWN },  /* ndigits 0: whole seconds (#3089) */
  { TY_TIME, "floor",     1,   1, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_round_to($r, $i0, 0)", TY_UNKNOWN },  /* a negative count raises (#3700) */
  { TY_TIME, "ceil",      0,   0, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_round_to($r, 0, 1)", TY_UNKNOWN },
  { TY_TIME, "ceil",      1,   1, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_round_to($r, $i0, 1)", TY_UNKNOWN },
  { TY_TIME, "round",     0,   0, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_round_to($r, 0, 2)", TY_UNKNOWN },
  { TY_TIME, "round",     1,   1, BF_ANY, TY_TIME,       BOPE_TEMPLATE, "sp_time_round_to($r, $i0, 2)", TY_UNKNOWN },
  { TY_TIME, "xmlschema", 1,   1, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_time_iso8601_frac($r, $i0)", TY_UNKNOWN },  /* fraction digits (#3094) */
  { TY_TIME, "xmlschema", 0, 127, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_time_iso8601($r)", TY_UNKNOWN },
  { TY_TIME, "deconstruct_keys", 1,   1, BF_ANY, TY_POLY,       BOPE_NONE },  /* a boxed Symbol => Integer hash */
  { TY_TIME, "strftime",  1,   1, BF_ANY, TY_STRING,     BOPE_TEMPLATE, "sp_time_strftime_s($r, $s0)", TY_UNKNOWN },
  { TY_TIME, "strftime",   0, 127, BF_ANY, TY_STRING,     BOPE_NONE },
  { TY_TIME, "to_f",      0, 127, BF_ANY, TY_FLOAT,      BOPE_TEMPLATE, "({ SP_TIME_TMP(_t$t) = ($r); _t$t->rd ? sp_timev_to_f(*_t$t) : sp_time_ns_to_f(_t$t->tv_sec, _t$t->tv_nsec); })", TY_UNKNOWN },  /* one read of the receiver (#2865) */
  { TY_TIME, "subsec",    0, 127, BF_ANY, TY_POLY,       BOPE_TEMPLATE, "({ SP_TIME_TMP(_t$t) = $r; sp_time_subsec_box(_t$t); })", TY_UNKNOWN },  /* Integer 0 for a whole second, else a Rational */
  { TY_TIME, "<",          0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_TIME, ">",          0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_TIME, "<=",         0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_TIME, ">=",         0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_TIME, "==",         0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_TIME, "!=",         0, 127, BF_ANY, TY_BOOL,       BOPE_NONE },
  /* The concurrency handles: Fiber, Thread, Queue (SizedQueue too: one
     kind, told apart at run time by its bound), Mutex and
     ConditionVariable. Inference typed most names for any arity where
     codegen emits only some, so a name often has a codegen row for its
     arity and a wider BOPE_NONE row after it that only types the call. */

  /* Fiber. #inspect / #to_s are emitted here but were never typed by the
     Fiber rules, so they leave inference to the rules after them. */
  { TY_FIBER, "resume",        0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_FIBER_RESUME },
  { TY_FIBER, "transfer",      0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_FIBER_TRANSFER },
  { TY_FIBER, "raise",         0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_FIBER_RAISE, NULL, 0, 0, BOPF_KEYWORDS },
  /* the fiber's own storage by a literal key: what a `Fiber.attr_accessor`
     reader and writer (handle_attr_form) read and write on self */
  { TY_FIBER, "__storage_get", 1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_Fiber_attr_get($r, $e0)", BOP_K(TY_SYMBOL) },
  { TY_FIBER, "__storage_get", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_NONE },
  { TY_FIBER, "__storage_set", 2, 2, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = $b1; SP_GC_ROOT_RBVAL(_t$t); sp_Fiber_attr_set($r, $e0, _t$t); _t$t; })", BOP_K(TY_SYMBOL) },
  { TY_FIBER, "__storage_set", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_NONE },
  /* a prepended initialize's super(**opts) (desugar_fiber_prepended_init) */
  { TY_FIBER, "__fiber_init_opts", 1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE, "(sp_Fiber_init_opts($r, $b0), sp_box_nil())" },
  { TY_FIBER, "__fiber_init_opts", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_FIBER, "alive?",        0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,    BOPE_TEMPLATE, "sp_Fiber_alive($r)" },
  /* Fiber#value: resume until the fiber finishes, answering the last value */
  { TY_FIBER, "value",         0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_TEMPLATE, "sp_Fiber_resume($r, sp_box_nil())" },
  { TY_FIBER, "kill",          0, 0,            BF_ANY, TY_FIBER,   BOPE_TEMPLATE, "sp_Fiber_kill($r)" },
  { TY_FIBER, "kill",          0, BOP_ARGC_ANY, BF_ANY, TY_FIBER,   BOPE_NONE },   /* the receiver */
  /* the running fiber's storage as a Hash copy (or nil), or replaced by one */
  { TY_FIBER, "storage",       0, 0,            BF_ANY, TY_POLY,    BOPE_TEMPLATE, "sp_Fiber_storage_hash($r)" },
  { TY_FIBER, "storage=",      1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = $b0; SP_GC_ROOT_RBVAL(_t$t); sp_Fiber_storage_assign($r, _t$t); _t$t; })" },
  { TY_FIBER, "blocking?",     0, 0,            BF_ANY, TY_BOOL,    BOPE_TEMPLATE, "sp_Fiber_blocking_p($r)" },
  { TY_FIBER, "inspect",       0, 0,            BF_ANY, TY_STRING,  BOPE_TEMPLATE, "sp_Fiber_inspect($r)" },
  { TY_FIBER, "to_s",          0, 0,            BF_ANY, TY_STRING,  BOPE_TEMPLATE, "sp_Fiber_inspect($r)" },

  /* Thread (a green thread on the scheduler). The universal queries come
     first for each handle kind (#3124). NULL encodes nil, as it does for an
     exception: a slot holding a handle may hold nil, so nil? is not a flat
     false (#3483); frozen? is emitted by emit_call_recv's arm, which reads
     the GC header's bit. */
  { TY_THREAD, "class",   0, 0, BF_ANY, TY_CLASS,  BOPE_NONE },
  { TY_THREAD, "frozen?", 0, 0, BF_ANY, TY_BOOL,   BOPE_NONE },
  { TY_THREAD, "nil?",    0, 0, BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "(($r) == NULL)" },
  { TY_THREAD, "itself",  0, 0, BF_ANY, TY_THREAD, BOPE_TEMPLATE, "$r" },
  { TY_THREAD, "inspect", 0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_Thread_inspect($r)" },
  { TY_THREAD, "to_s",    0, 0, BF_ANY, TY_STRING, BOPE_TEMPLATE, "sp_Thread_inspect($r)" },
  { TY_THREAD, "value",   0, 0,            BF_ANY, TY_POLY,   BOPE_TEMPLATE, "sp_Thread_value($r)" },
  { TY_THREAD, "value",   0, BOP_ARGC_ANY, BF_ANY, TY_POLY,   BOPE_NONE },
  /* join, kill, exit, terminate, raise, wakeup and run answer the receiver.
     join(limit) waits at most limit seconds, nil on a timeout; the limit
     goes through emit_float_expr, so a poly value is unboxed by
     sp_poly_to_f (CRuby's "can't convert X into Float") */
  { TY_THREAD, "join",      0, 0,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_join($r)" },
  { TY_THREAD, "join",      1, 1,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_join_timeout($r, $f0)" },
  { TY_THREAD, "join",      0, BOP_ARGC_ANY, BF_ANY, TY_THREAD, BOPE_NONE },
  { TY_THREAD, "kill",      0, 0,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_kill_m($r)" },
  { TY_THREAD, "kill",      0, BOP_ARGC_ANY, BF_ANY, TY_THREAD, BOPE_NONE },
  { TY_THREAD, "exit",      0, 0,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_kill_m($r)" },
  { TY_THREAD, "exit",      0, BOP_ARGC_ANY, BF_ANY, TY_THREAD, BOPE_NONE },
  { TY_THREAD, "terminate", 0, 0,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_kill_m($r)" },
  { TY_THREAD, "terminate", 0, BOP_ARGC_ANY, BF_ANY, TY_THREAD, BOPE_NONE },
  { TY_THREAD, "raise",     0, BOP_ARGC_ANY, BF_ANY, TY_NIL,    BOPE_THREAD_RAISE, NULL, 0, 0, BOPF_KEYWORDS },  /* nil, as CRuby answers */
  { TY_THREAD, "wakeup",    0, 0,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_wakeup($r)" },
  { TY_THREAD, "wakeup",    0, BOP_ARGC_ANY, BF_ANY, TY_THREAD, BOPE_NONE },
  { TY_THREAD, "run",       0, 0,            BF_ANY, TY_THREAD, BOPE_TEMPLATE, "sp_Thread_run($r)" },
  { TY_THREAD, "run",       0, BOP_ARGC_ANY, BF_ANY, TY_THREAD, BOPE_NONE },
  { TY_THREAD, "alive?",    0, 0,            BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_Thread_alive($r)" },
  { TY_THREAD, "alive?",    0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,   BOPE_NONE },
  { TY_THREAD, "stop?",     0, 0,            BF_ANY, TY_BOOL,   BOPE_TEMPLATE, "sp_Thread_stop_p($r)" },
  { TY_THREAD, "stop?",     0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,   BOPE_NONE },
  { TY_THREAD, "report_on_exception",  0, 0,            BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Thread_get_report($r)" },
  { TY_THREAD, "report_on_exception",  0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_THREAD, "report_on_exception=", 1, 1,            BF_ANY, TY_POLY, BOPE_TEMPLATE, "({ sp_thread *_t$t = $r; SP_GC_ROOT(_t$t); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_Thread_set_report(_t$t, sp_poly_truthy(_t$u)); _t$u; })" },
  { TY_THREAD, "report_on_exception=", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_THREAD, "abort_on_exception",   0, 0,            BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Thread_get_abort($r)" },
  { TY_THREAD, "abort_on_exception",   0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_THREAD, "abort_on_exception=",  1, 1,            BF_ANY, TY_POLY, BOPE_TEMPLATE, "({ sp_thread *_t$t = $r; SP_GC_ROOT(_t$t); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_Thread_set_abort(_t$t, sp_poly_truthy(_t$u)); _t$u; })" },
  { TY_THREAD, "abort_on_exception=",  0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_THREAD, "status",    0, 0,            BF_ANY, TY_POLY,   BOPE_TEMPLATE, "sp_Thread_status($r)" },
  { TY_THREAD, "status",    0, BOP_ARGC_ANY, BF_ANY, TY_POLY,   BOPE_NONE },
  { TY_THREAD, "name",      0, 0,            BF_ANY, TY_POLY,   BOPE_TEMPLATE, "sp_Thread_get_name($r)" },
  { TY_THREAD, "name",      0, BOP_ARGC_ANY, BF_ANY, TY_POLY,   BOPE_NONE },
  { TY_THREAD, "name=",     1, 1,            BF_ANY, TY_POLY,   BOPE_TEMPLATE, "({ sp_thread *_t$t = $r; SP_GC_ROOT(_t$t); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_Thread_set_name(_t$t, sp_thread_name_arg(_t$u)); _t$u; })" },
  { TY_THREAD, "name=",     0, BOP_ARGC_ANY, BF_ANY, TY_POLY,   BOPE_NONE },
  { TY_THREAD, "priority",  0, 0,            BF_ANY, TY_INT,    BOPE_TEMPLATE, "sp_Thread_get_priority($r)" },
  { TY_THREAD, "priority",  0, BOP_ARGC_ANY, BF_ANY, TY_INT,    BOPE_NONE },
  { TY_THREAD, "priority=", 1, 1,            BF_ANY, TY_POLY,   BOPE_TEMPLATE, "({ sp_RbVal _pv = $b0; sp_Thread_set_priority($r, sp_num2int(_pv)); _pv; })" },
  { TY_THREAD, "priority=", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY,   BOPE_NONE },
  { TY_THREAD, "equal?",    1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "((void *)($r) == (void *)($e0))", BOP_K(TY_THREAD) },
  { TY_THREAD, "equal?",    0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,   BOPE_NONE },
  /* fiber-local storage (t[:key] / t[:key] = v / t.key?(:key) / t.keys) and
     thread-local variables (thread_variable_get / _set / ? / thread_variables)
     use separate per-thread maps (t->tls vs t->tvars), matching CRuby. */
  { TY_THREAD, "[]",   1, 1, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_Thread_tls_get($r, $e0)", BOP_K(TY_SYMBOL) },
  { TY_THREAD, "[]",   1, 1, BF_ANY, TY_POLY, BOPE_THREAD_TLS },
  { TY_THREAD, "[]",   0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_THREAD, "[]=",  2, 2, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_Thread_tls_set($r, $e0, $b1)", BOP_K(TY_SYMBOL) },
  { TY_THREAD, "[]=",  2, 2, BF_ANY, TY_POLY, BOPE_THREAD_TLS },
  { TY_THREAD, "[]=",  0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_THREAD, "key?", 1, 1, BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Thread_tls_key($r, $e0)", BOP_K(TY_SYMBOL) },
  { TY_THREAD, "key?", 1, 1, BF_ANY, TY_BOOL, BOPE_THREAD_TLS },
  { TY_THREAD, "key?", 0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_THREAD, "fetch", 1, 2, BF_NONE, TY_POLY, BOPE_THREAD_TLS },
  { TY_THREAD, "thread_variable_get", 1, 1,            BF_ANY, TY_POLY, BOPE_THREAD_TLS },
  { TY_THREAD, "thread_variable_get", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_THREAD, "thread_variable_set", 2, 2,            BF_ANY, TY_POLY, BOPE_THREAD_TLS },
  { TY_THREAD, "thread_variable_set", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY, BOPE_NONE },
  { TY_THREAD, "thread_variable?",    1, 1,            BF_ANY, TY_BOOL, BOPE_THREAD_TLS },
  { TY_THREAD, "thread_variable?",    0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_THREAD, "keys", 0, 0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_Thread_tls_keys($r)" },
  { TY_THREAD, "thread_variables", 0, 0, BF_ANY, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_Thread_tvar_keys($r)" },

  /* Queue (a thread-safe FIFO on the scheduler). push and pop take a
     non_block flag and a timeout: keyword, so their arity counts the
     keyword hash; the emitter declines a form it does not take. push,
     close and clear answer the receiver. */
  { TY_QUEUE, "class",   0, 0, BF_ANY, TY_CLASS, BOPE_NONE },
  { TY_QUEUE, "frozen?", 0, 0, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_QUEUE, "nil?",    0, 0, BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "(($r) == NULL)" },
  { TY_QUEUE, "itself",  0, 0, BF_ANY, TY_QUEUE, BOPE_TEMPLATE, "$r" },
  /* Queue and SizedQueue have no initialize_copy: dup and clone raise
     NoMethodError for it (sp_Queue_copy_error) */
  { TY_QUEUE, "dup",     0, 0, BF_ANY, TY_QUEUE, BOPE_TEMPLATE, "sp_Queue_copy_error($r)" },
  { TY_QUEUE, "clone",   0, 0, BF_ANY, TY_QUEUE, BOPE_TEMPLATE, "sp_Queue_copy_error($r)", 0, 0, BOPF_KEYWORDS },
  { TY_QUEUE, "pop",     0, 2,            BF_ANY, TY_POLY,  BOPE_QUEUE_POP },
  { TY_QUEUE, "pop",     0, BOP_ARGC_ANY, BF_ANY, TY_POLY,  BOPE_NONE },
  { TY_QUEUE, "shift",   0, 2,            BF_ANY, TY_POLY,  BOPE_QUEUE_POP },
  { TY_QUEUE, "shift",   0, BOP_ARGC_ANY, BF_ANY, TY_POLY,  BOPE_NONE },
  { TY_QUEUE, "deq",     0, 2,            BF_ANY, TY_POLY,  BOPE_QUEUE_POP },
  { TY_QUEUE, "deq",     0, BOP_ARGC_ANY, BF_ANY, TY_POLY,  BOPE_NONE },
  { TY_QUEUE, "push",    1, 3,            BF_ANY, TY_QUEUE, BOPE_QUEUE_PUSH },
  { TY_QUEUE, "push",    0, BOP_ARGC_ANY, BF_ANY, TY_QUEUE, BOPE_NONE },
  { TY_QUEUE, "<<",      1, 3,            BF_ANY, TY_QUEUE, BOPE_QUEUE_PUSH },
  { TY_QUEUE, "<<",      0, BOP_ARGC_ANY, BF_ANY, TY_QUEUE, BOPE_NONE },
  { TY_QUEUE, "enq",     1, 3,            BF_ANY, TY_QUEUE, BOPE_QUEUE_PUSH },
  { TY_QUEUE, "enq",     0, BOP_ARGC_ANY, BF_ANY, TY_QUEUE, BOPE_NONE },
  { TY_QUEUE, "close",   0, 0,            BF_ANY, TY_QUEUE, BOPE_TEMPLATE, "({ sp_queue *_t$t = $r; sp_Queue_close(_t$t); _t$t; })" },
  { TY_QUEUE, "close",   0, BOP_ARGC_ANY, BF_ANY, TY_QUEUE, BOPE_NONE },
  { TY_QUEUE, "clear",   0, 0,            BF_ANY, TY_QUEUE, BOPE_TEMPLATE, "({ sp_queue *_t$t = $r; sp_Queue_clear(_t$t); _t$t; })" },
  { TY_QUEUE, "clear",   0, BOP_ARGC_ANY, BF_ANY, TY_QUEUE, BOPE_NONE },
  { TY_QUEUE, "size",    0, 0,            BF_ANY, TY_INT,   BOPE_TEMPLATE, "sp_Queue_size($r)" },
  { TY_QUEUE, "size",    0, BOP_ARGC_ANY, BF_ANY, TY_INT,   BOPE_NONE },
  { TY_QUEUE, "length",  0, 0,            BF_ANY, TY_INT,   BOPE_TEMPLATE, "sp_Queue_size($r)" },
  { TY_QUEUE, "length",  0, BOP_ARGC_ANY, BF_ANY, TY_INT,   BOPE_NONE },
  { TY_QUEUE, "max",     0, 0,            BF_ANY, TY_INT,   BOPE_TEMPLATE, "sp_queue_max_reader($r)" },
  { TY_QUEUE, "max",     0, BOP_ARGC_ANY, BF_ANY, TY_INT,   BOPE_NONE },
  { TY_QUEUE, "max=",    1, 1,            BF_ANY, TY_POLY,  BOPE_TEMPLATE, "({ sp_queue *_t$t = $r; SP_GC_ROOT(_t$t); sp_int _t$u = $i0; sp_queue_max_writable_v(_t$t, sp_box_int(_t$u)); sp_Queue_set_max(_t$t, _t$u); sp_box_int(_t$u); })", BOP_K(TY_INT) },
  /* another argument converts at run time, raising CRuby's TypeError */
  { TY_QUEUE, "max=",    1, 1,            BF_ANY, TY_POLY,  BOPE_TEMPLATE, "({ sp_queue *_t$t = $r; SP_GC_ROOT(_t$t); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_queue_max_writable_v(_t$t, _t$u); sp_Queue_set_max(_t$t, sp_poly_arg_int_chk(_t$u)); _t$u; })" },
  { TY_QUEUE, "max=",    0, BOP_ARGC_ANY, BF_ANY, TY_INT,   BOPE_NONE },
  { TY_QUEUE, "num_waiting", 0, 0,            BF_ANY, TY_INT, BOPE_TEMPLATE, "sp_Queue_num_waiting($r)" },
  { TY_QUEUE, "num_waiting", 0, BOP_ARGC_ANY, BF_ANY, TY_INT, BOPE_NONE },
  { TY_QUEUE, "empty?",  0, 0,            BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "sp_Queue_empty($r)" },
  { TY_QUEUE, "empty?",  0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_QUEUE, "closed?", 0, 0,            BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "sp_Queue_closed($r)" },
  { TY_QUEUE, "closed?", 0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,  BOPE_NONE },

  /* Mutex. lock and unlock answer the receiver; synchronize, the block's
     value, is emitted by the generic block handler; sleep answers nil on a
     timeout, else the seconds slept. */
  { TY_MUTEX, "class",       0, 0, BF_ANY, TY_CLASS, BOPE_NONE },
  { TY_MUTEX, "frozen?",     0, 0, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_MUTEX, "nil?",        0, 0, BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "(($r) == NULL)" },
  { TY_MUTEX, "itself",      0, 0, BF_ANY, TY_MUTEX, BOPE_TEMPLATE, "$r" },
  { TY_MUTEX, "lock",        0, 0,            BF_ANY, TY_MUTEX, BOPE_TEMPLATE, "({ sp_mutex *_t$t = $r; sp_Mutex_lock(_t$t); _t$t; })" },
  { TY_MUTEX, "lock",        0, BOP_ARGC_ANY, BF_ANY, TY_MUTEX, BOPE_NONE },
  { TY_MUTEX, "unlock",      0, 0,            BF_ANY, TY_MUTEX, BOPE_TEMPLATE, "({ sp_mutex *_t$t = $r; sp_Mutex_unlock(_t$t); _t$t; })" },
  { TY_MUTEX, "unlock",      0, BOP_ARGC_ANY, BF_ANY, TY_MUTEX, BOPE_NONE },
  { TY_MUTEX, "try_lock",    0, 0,            BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "sp_Mutex_try_lock($r)" },
  { TY_MUTEX, "try_lock",    0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_MUTEX, "locked?",     0, 0,            BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "sp_Mutex_locked($r)" },
  { TY_MUTEX, "locked?",     0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_MUTEX, "owned?",      0, 0,            BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "sp_Mutex_owned($r)" },
  { TY_MUTEX, "owned?",      0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_MUTEX, "mon_owned?",  0, 0,            BF_ANY, TY_BOOL,  BOPE_TEMPLATE, "sp_Mutex_owned(sp_monitor_check($r, \"mon_owned?\"))" },
  { TY_MUTEX, "mon_owned?",  0, BOP_ARGC_ANY, BF_ANY, TY_BOOL,  BOPE_NONE },
  { TY_MUTEX, "__monitor_check", 1, 1,        BF_ANY, TY_MUTEX, BOPE_TEMPLATE, "sp_monitor_check($r, $s0)" },
  /* Monitor's own names (sp_monitor_check: a Mutex has none of them);
     enter and exit answer nil, as CRuby's */
  { TY_MUTEX, "enter",         0, 0,            BF_ANY, TY_NIL,  BOPE_TEMPLATE, "((void)sp_Mutex_lock(sp_monitor_check($r, \"enter\")), 0)" },
  { TY_MUTEX, "enter",         0, BOP_ARGC_ANY, BF_ANY, TY_NIL,  BOPE_NONE },
  { TY_MUTEX, "mon_enter",     0, 0,            BF_ANY, TY_NIL,  BOPE_TEMPLATE, "((void)sp_Mutex_lock(sp_monitor_check($r, \"mon_enter\")), 0)" },
  { TY_MUTEX, "mon_enter",     0, BOP_ARGC_ANY, BF_ANY, TY_NIL,  BOPE_NONE },
  { TY_MUTEX, "exit",          0, 0,            BF_ANY, TY_NIL,  BOPE_TEMPLATE, "((void)sp_Monitor_exit(sp_monitor_check($r, \"exit\")), 0)" },
  { TY_MUTEX, "exit",          0, BOP_ARGC_ANY, BF_ANY, TY_NIL,  BOPE_NONE },
  { TY_MUTEX, "mon_exit",      0, 0,            BF_ANY, TY_NIL,  BOPE_TEMPLATE, "((void)sp_Monitor_exit(sp_monitor_check($r, \"mon_exit\")), 0)" },
  { TY_MUTEX, "mon_exit",      0, BOP_ARGC_ANY, BF_ANY, TY_NIL,  BOPE_NONE },
  { TY_MUTEX, "try_enter",     0, 0,            BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Mutex_try_lock(sp_monitor_check($r, \"try_enter\"))" },
  { TY_MUTEX, "try_enter",     0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_MUTEX, "mon_try_enter", 0, 0,            BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Mutex_try_lock(sp_monitor_check($r, \"mon_try_enter\"))" },
  { TY_MUTEX, "mon_try_enter", 0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_MUTEX, "try_mon_enter", 0, 0,            BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Mutex_try_lock(sp_monitor_check($r, \"try_mon_enter\"))" },
  { TY_MUTEX, "try_mon_enter", 0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_MUTEX, "mon_locked?",   0, 0,            BF_ANY, TY_BOOL, BOPE_TEMPLATE, "sp_Mutex_locked(sp_monitor_check($r, \"mon_locked?\"))" },
  { TY_MUTEX, "mon_locked?",   0, BOP_ARGC_ANY, BF_ANY, TY_BOOL, BOPE_NONE },
  { TY_MUTEX, "synchronize", 0, BOP_ARGC_ANY, BF_ANY, TY_POLY,  BOPE_NONE },
  { TY_MUTEX, "sleep",       0, 1,            BF_ANY, TY_POLY,  BOPE_MUTEX_SLEEP },
  { TY_MUTEX, "sleep",       0, BOP_ARGC_ANY, BF_ANY, TY_POLY,  BOPE_NONE },

  /* ConditionVariable. #wait answers nil (timed out) or the Integer
     seconds slept, as CRuby; signal and broadcast answer the receiver. */
  { TY_CONDVAR, "class",     0, 0, BF_ANY, TY_CLASS,   BOPE_NONE },
  { TY_CONDVAR, "frozen?",   0, 0, BF_ANY, TY_BOOL,    BOPE_NONE },
  { TY_CONDVAR, "nil?",      0, 0, BF_ANY, TY_BOOL,    BOPE_TEMPLATE, "(($r) == NULL)" },
  { TY_CONDVAR, "itself",    0, 0, BF_ANY, TY_CONDVAR, BOPE_TEMPLATE, "$r" },
  { TY_CONDVAR, "wait",      1, 2,            BF_ANY, TY_POLY,    BOPE_CONDVAR_WAIT },
  { TY_CONDVAR, "wait",      0, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_NONE },
  { TY_CONDVAR, "signal",    0, 0,            BF_ANY, TY_CONDVAR, BOPE_TEMPLATE, "({ sp_condvar *_t$t = $r; sp_CondVar_signal(_t$t); _t$t; })" },
  { TY_CONDVAR, "signal",    0, BOP_ARGC_ANY, BF_ANY, TY_CONDVAR, BOPE_NONE },
  { TY_CONDVAR, "broadcast", 0, 0,            BF_ANY, TY_CONDVAR, BOPE_TEMPLATE, "({ sp_condvar *_t$t = $r; sp_CondVar_broadcast(_t$t); _t$t; })" },
  { TY_CONDVAR, "broadcast", 0, BOP_ARGC_ANY, BF_ANY, TY_CONDVAR, BOPE_NONE },

  /* IO / File (sp_File *, NULL is nil): the calls typed by name and arity.
     sync= (its argument), the socket methods (a feature), io/console's
     raw and noecho (desugar_io_console_modes), the *_nonblock family
     (exception: false) and the each_* iterators (they type the block
     parameter) stay in infer_call_inner; a name with no rule there is
     poly. */
  { TY_IO, "respond_to?",    0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },  /* true or false whatever the name */
  { TY_IO, "timeout",        0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "timeout=",       0, 127, BF_ANY, TY_UNKNOWN,  BOPE_NONE },
  { TY_IO, "read",           0,   0, BF_ANY, TY_STRING,   BOPE_TEMPLATE, "sp_File_read($r)", TY_UNKNOWN },
  { TY_IO, "read",           1, 127, BF_ANY, TY_STRING,   BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_DIR, "read",          0,   0, BF_ANY, TY_STRING,   BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_DIR, "entries",       0,   0, BF_ANY, TY_STR_ARRAY, BOPE_TEMPLATE, "sp_Dir_entries_h($r, 0)" },
  { TY_DIR, "children",      0,   0, BF_ANY, TY_STR_ARRAY, BOPE_TEMPLATE, "sp_Dir_entries_h($r, 1)" },
  { TY_IO, "gets",           0, 127, BF_ANY, TY_STRING,   BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS | BOPF_MAY_NIL },
  { TY_IO, "path",           0, 127, BF_ANY, TY_STRING,   BOPE_TEMPLATE, "sp_IO_path($r)", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_IO, "to_path",        0, 127, BF_ANY, TY_STRING,   BOPE_TEMPLATE, "sp_IO_path($r)", TY_UNKNOWN, 0, BOPF_MAY_NIL },
  { TY_IO, "getc",           0, 127, BF_ANY, TY_STRING,   BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_IO, "readchar",       0, 127, BF_ANY, TY_STRING,   BOPE_NONE },
  { TY_IO, "readpartial",    0, 127, BF_ANY, TY_STRING,   BOPE_NONE },
  { TY_IO, "sysread",        0, 127, BF_ANY, TY_STRING,   BOPE_NONE },
  { TY_IO, "ftype",          0,   0, BF_ANY, TY_STRING,   BOPE_TEMPLATE, "sp_stat_ftype(sp_stat_extended_recv($r, \"ftype\"))", TY_UNKNOWN },   /* a stat's; a File handle has none */
  { TY_IO, "ftype",          0, 127, BF_ANY, TY_STRING,   BOPE_NONE },
  { TY_IO, "pread",          0, 127, BF_ANY, TY_STRING,   BOPE_NONE },
  { TY_IO, "write",          0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "syswrite",       0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "seek",           1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_seek($r, $o0, 0)", TY_UNKNOWN },
  { TY_IO, "seek",           2, 127, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_seek($r, $o0, sp_io_whence($b1))", TY_UNKNOWN },
  { TY_IO, "seek",           0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "rewind",         0, 127, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_rewind($r)", TY_UNKNOWN },
  { TY_IO, "to_i",           0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_fileno($r)", TY_UNKNOWN },
  { TY_IO, "to_i",           0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "lineno",         0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "lineno=",        1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_set_lineno($r, $i0)", TY_UNKNOWN },
  { TY_IO, "lineno=",        0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "pos=",           1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$[({ sp_int _t$t = $o0; sp_File_seek($r, _t$t, 0); _t$t; })$]", TY_UNKNOWN },
  { TY_IO, "pos=",           0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "truncate",       1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_truncate($r, $o0)", TY_UNKNOWN },
  { TY_IO, "truncate",       0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "fsync",          0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_fsync($r)", TY_UNKNOWN },
  { TY_IO, "fsync",          0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "fdatasync",      0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_fsync($r)", TY_UNKNOWN },
  { TY_IO, "fdatasync",      0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "getbyte",        0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "sysseek",        1,   1, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "sysseek",        2,   2, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "sysseek",        1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_sysseek($r, $o0, 0)", TY_UNKNOWN },
  { TY_IO, "sysseek",        2,   2, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_sysseek($r, $o0, sp_io_whence($b1))", TY_UNKNOWN },
  { TY_IO, "sysseek",        0, 127, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST },
  { TY_IO, "size",           0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_oint_arg(sp_stat_size($r))", TY_UNKNOWN },  /* nil only when the stat failed */
  { TY_IO, "size",           0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "chmod",          1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_chmod($r, $i0)", TY_UNKNOWN },
  { TY_IO, "chmod",          0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "mode",           0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_stat_mode($r)", TY_UNKNOWN },
  { TY_IO, "mode",           0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "readbyte",       0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "fcntl",          1,   1, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "fcntl",          2,   2, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "fcntl",          1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_fcntl_v($r, $b0, sp_box_nil())", TY_UNKNOWN },
  { TY_IO, "fcntl",          2,   2, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_fcntl_v($r, $b0, $b1)", TY_UNKNOWN },
  { TY_IO, "fcntl",          0, 127, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST },
  { TY_IO, "ioctl",          1,   1, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "ioctl",          2,   2, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "ioctl",          1,   1, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_ioctl($r, $b0, sp_box_nil())", TY_UNKNOWN },
  { TY_IO, "ioctl",          2,   2, BF_ANY, TY_INT,      BOPE_TEMPLATE, "sp_File_ioctl($r, $b0, $b1)", TY_UNKNOWN },
  { TY_IO, "ioctl",          0, 127, BF_ANY, TY_INT,      BOPE_IO_IOCTL_LIST },
  { TY_IO, "pwrite",         0, 127, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "chown",          2,   2, BF_ANY, TY_INT,      BOPE_NONE },  /* #3104 */
  { TY_IO, "flock",          1,   1, BF_ANY, TY_POLY,     BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "flock",          1,   1, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "sp_File_flock($r, $i0)", TY_UNKNOWN },
  { TY_IO, "flock",          0, 127, BF_ANY, TY_POLY,     BOPE_IO_IOCTL_LIST },  /* 0, or false for a held LOCK_NB */
  { TY_IO, "print",          0, 127, BF_ANY, TY_NIL,      BOPE_NONE },
  { TY_IO, "puts",           0, 127, BF_ANY, TY_NIL,      BOPE_NONE },
  { TY_IO, "binmode",        0, 127, BF_ANY, TY_IO,       BOPE_TEMPLATE, "({ sp_File *_t$t = $r; sp_File_set_binmode(_t$t); _t$t; })", TY_UNKNOWN },
  /* an Encoding, its name, "ext:int" or nil: sp_File_set_encoding */
  { TY_IO, "set_encoding",   1,   1, BF_NONE, TY_IO,      BOPE_TEMPLATE, "sp_File_set_encoding($r, $b0, sp_box_nil())",
    BOP_K(TY_POLY) | BOP_K(TY_STRING) | BOP_K(TY_NIL), 0, BOPF_SELF },
  { TY_IO, "set_encoding",   2,   2, BF_NONE, TY_IO,      BOPE_TEMPLATE, "sp_File_set_encoding($r, $b0, $b1)",
    BOP_K(TY_POLY) | BOP_K(TY_STRING) | BOP_K(TY_NIL), BOP_K(TY_POLY) | BOP_K(TY_STRING) | BOP_K(TY_NIL), BOPF_SELF },
  { TY_IO, "set_encoding",   1,   2, BF_NONE, TY_IO,      BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* options: not yet */
  { TY_IO, "autoclose?",     0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_File_autoclose_p($r)", TY_UNKNOWN },
  { TY_IO, "autoclose?",     0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "==",             0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "equal?",         0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "eql?",           0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "binmode?",       0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_File_binmode_p($r)", TY_UNKNOWN },
  { TY_IO, "binmode?",       0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "close_on_exec?", 0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_File_close_on_exec_p($r)", TY_UNKNOWN },
  { TY_IO, "close_on_exec?", 0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "close_on_exec=", 0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "autoclose=",     0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "file?",          0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 0)", TY_UNKNOWN },
  { TY_IO, "file?",          0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },  /* File::Stat predicates: a stat is the handle itself */
  { TY_IO, "directory?",     0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 1)", TY_UNKNOWN },
  { TY_IO, "directory?",     0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "symlink?",       0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 2)", TY_UNKNOWN },
  { TY_IO, "symlink?",       0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "owned?",         0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 3)", TY_UNKNOWN },
  { TY_IO, "owned?",         0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "grpowned?",      0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 4)", TY_UNKNOWN },
  { TY_IO, "grpowned?",      0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "setuid?",        0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 5)", TY_UNKNOWN },
  { TY_IO, "setuid?",        0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "setgid?",        0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 6)", TY_UNKNOWN },
  { TY_IO, "setgid?",        0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "sticky?",        0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 7)", TY_UNKNOWN },
  { TY_IO, "sticky?",        0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "socket?",        0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_type_pred($r, 8)", TY_UNKNOWN },
  { TY_IO, "socket?",        0, 127, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "uid",            0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 0)$>", TY_UNKNOWN },  /* File::Stat fields (#3765); size? is int-or-nil (an oint) */
  { TY_IO, "gid",            0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 1)$>", TY_UNKNOWN },
  { TY_IO, "nlink",          0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 2)$>", TY_UNKNOWN },
  { TY_IO, "dev",            0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 3)$>", TY_UNKNOWN },
  { TY_IO, "ino",            0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 4)$>", TY_UNKNOWN },
  { TY_IO, "blksize",        0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 5)$>", TY_UNKNOWN },
  { TY_IO, "blocks",         0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 6)$>", TY_UNKNOWN },
  { TY_IO, "rdev",           0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field($r, 7)$>", TY_UNKNOWN },
  { TY_IO, "dev_major",      0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field(sp_stat_extended_recv($r, \"dev_major\"), 8)$>", TY_UNKNOWN },
  { TY_IO, "dev_minor",      0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field(sp_stat_extended_recv($r, \"dev_minor\"), 9)$>", TY_UNKNOWN },
  { TY_IO, "world_readable?",0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field(sp_stat_extended_recv($r, \"world_readable?\"), 10)$>", TY_UNKNOWN },   /* the permission bits, nil unless others may read */
  { TY_IO, "world_writable?",0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_field(sp_stat_extended_recv($r, \"world_writable?\"), 11)$>", TY_UNKNOWN },   /* the permission bits, nil unless others may write */
  { TY_IO, "size?",          0,   0, BF_ANY, TY_INT,      BOPE_TEMPLATE, "$<sp_stat_size_q($r)$>", TY_UNKNOWN },   /* nil when the stat fails or the size is 0 */
  { TY_IO, "pipe?",          0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 0)", TY_UNKNOWN },
  { TY_IO, "zero?",          0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 1)", TY_UNKNOWN },
  { TY_IO, "readable?",      0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 2)", TY_UNKNOWN },
  { TY_IO, "writable?",      0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 3)", TY_UNKNOWN },
  { TY_IO, "executable?",    0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 4)", TY_UNKNOWN },
  { TY_IO, "executable_real?",0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred(sp_stat_extended_recv($r, \"executable_real?\"), 8)", TY_UNKNOWN },
  { TY_IO, "readable_real?", 0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred(sp_stat_extended_recv($r, \"readable_real?\"), 9)", TY_UNKNOWN },
  { TY_IO, "writable_real?", 0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred(sp_stat_extended_recv($r, \"writable_real?\"), 10)", TY_UNKNOWN },
  { TY_IO, "blockdev?",      0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 5)", TY_UNKNOWN },
  { TY_IO, "chardev?",       0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "sp_stat_pred($r, 6)", TY_UNKNOWN },
  { TY_IO, "inspect",        0,   0, BF_ANY, TY_STRING,   BOPE_TEMPLATE, "sp_File_inspect($r)", TY_UNKNOWN },
  { TY_IO, "nil?",           0,   0, BF_ANY, TY_BOOL,     BOPE_TEMPLATE, "(($r) == NULL)", TY_UNKNOWN },
  { TY_IO, "is_a?",          1,   1, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "kind_of?",       1,   1, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "instance_of?",   1,   1, BF_ANY, TY_BOOL,     BOPE_NONE },
  { TY_IO, "hash",           0,   0, BF_ANY, TY_INT,      BOPE_NONE },  /* Object's, on the handle */
  { TY_IO, "object_id",      0,   0, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "__id__",         0,   0, BF_ANY, TY_INT,      BOPE_NONE },
  { TY_IO, "wait_readable",  0, 127, BF_ANY, TY_POLY,     BOPE_NONE },  /* true, the handle or nil */
  { TY_IO, "wait_writable",  0, 127, BF_ANY, TY_IO,       BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_IO, "wait_priority",  0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "wait",           0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "to_io",          0,   0, BF_ANY, TY_IO,       BOPE_TEMPLATE, "($r)", TY_UNKNOWN },
  { TY_IO, "to_io",          0, 127, BF_ANY, TY_IO,       BOPE_NONE },
  { TY_IO, "reopen",         1, 127, BF_ANY, TY_IO,       BOPE_TEMPLATE, "sp_File_reopen_io($r, $e0)", BOP_K(TY_IO) },
  { TY_IO, "reopen",         0, 127, BF_ANY, TY_IO,       BOPE_NONE },
  { TY_IO, "set_encoding_by_bom", 0, 0, BF_ANY, TY_POLY, BOPE_TEMPLATE, "sp_File_set_encoding_by_bom($r)", 0, 0, BOPF_MAY_NIL },
  { TY_IO, "external_encoding", 0, 0, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "sp_File_external_encoding($r)", 0, 0, BOPF_MAY_NIL },  /* an Encoding or nil */
  { TY_IO, "stat",           0,   0, BF_ANY, TY_IO,       BOPE_TEMPLATE, "sp_io_stat_handle($r)", TY_UNKNOWN },
  { TY_IO, "stat",           0, 127, BF_ANY, TY_IO,       BOPE_NONE },
  { TY_IO, "lstat",          0,   0, BF_ANY, TY_IO,       BOPE_TEMPLATE, "sp_file_lstat_handle(sp_File_path($r))", TY_UNKNOWN },
  { TY_IO, "lstat",          0, 127, BF_ANY, TY_IO,       BOPE_NONE },
  { TY_IO, "<<",             0, 127, BF_ANY, TY_IO,       BOPE_NONE },
  { TY_IO, "ungetbyte",      1,   1, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File_ungetbyte($r, $i0); sp_box_nil(); })", TY_UNKNOWN },
  { TY_IO, "ungetbyte",      0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "advise",         1,   1, BF_ANY, TY_POLY,     BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "advise",         2,   2, BF_ANY, TY_POLY,     BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "advise",         3,   3, BF_ANY, TY_POLY,     BOPE_IO_IOCTL_LIST, NULL, 0, 0, BOPF_SPREAD },
  { TY_IO, "advise",         1,   1, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File_advise_v($r, $b0, sp_box_nil(), sp_box_nil()); sp_box_nil(); })", TY_UNKNOWN },
  { TY_IO, "advise",         2,   2, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File_advise_v($r, $b0, $b1, sp_box_nil()); sp_box_nil(); })", TY_UNKNOWN },
  { TY_IO, "advise",         3,   3, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File_advise_v($r, $b0, $b1, $b2); sp_box_nil(); })", TY_UNKNOWN },
  { TY_IO, "advise",         0, 127, BF_ANY, TY_POLY,     BOPE_IO_IOCTL_LIST },
  { TY_IO, "close_read",     0,   0, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File_close_half($r, 1); sp_box_nil(); })", TY_UNKNOWN },
  { TY_IO, "close_read",     0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "close_write",    0,   0, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File_close_half($r, 0); sp_box_nil(); })", TY_UNKNOWN },
  { TY_IO, "close_write",    0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "putc",           1,   1, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "sp_File_putc($r, $b0)", TY_UNKNOWN },
  { TY_IO, "putc",           0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "printf",         0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "ungetc",         1,   1, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "sp_File_ungetc($r, $b0)", TY_UNKNOWN },
  { TY_IO, "ungetc",         0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "pid",            0,   0, BF_ANY, TY_POLY,     BOPE_TEMPLATE, "({ sp_File *_t$t = $r; SP_IO_OPEN(_t$t); sp_io_popen_pid(_t$t); })", TY_UNKNOWN },
  { TY_IO, "pid",            0, 127, BF_ANY, TY_POLY,     BOPE_NONE },
  { TY_IO, "mtime",          0,   0, BF_ANY, TY_TIME,     BOPE_TEMPLATE, "sp_stat_handle_time($r, 0)", TY_UNKNOWN },
  { TY_IO, "mtime",          0, 127, BF_ANY, TY_TIME,     BOPE_NONE },
  { TY_IO, "atime",          0,   0, BF_ANY, TY_TIME,     BOPE_TEMPLATE, "sp_stat_handle_time($r, 1)", TY_UNKNOWN },
  { TY_IO, "atime",          0, 127, BF_ANY, TY_TIME,     BOPE_NONE },
  { TY_IO, "ctime",          0,   0, BF_ANY, TY_TIME,     BOPE_TEMPLATE, "sp_stat_handle_time($r, 2)", TY_UNKNOWN },
  { TY_IO, "ctime",          0, 127, BF_ANY, TY_TIME,     BOPE_NONE },
  { TY_IO, "birthtime",      0,   0, BF_ANY, TY_TIME,     BOPE_TEMPLATE, "sp_io_birthtime($r)", TY_UNKNOWN },
  { TY_IO, "birthtime",      0, 127, BF_ANY, TY_TIME,     BOPE_NONE },
  /* io/console's size, [rows, cols], and its writer, which answers its
     Integer Array: a writer's other operand is converted when it runs
     (sp_poly_winsize_arg). Rows of the library, which
     the default require mode provides whether or not the program requires
     it; under strict require a program without the require has none. */
  { TY_IO, "winsize",        0,   0, BF_ANY, TY_INT_ARRAY, BOPE_TEMPLATE, "sp_File_winsize($r)", 0, 0, 0, 0, "io/console" },
  { TY_IO, "winsize",        0, 127, BF_ANY, TY_INT_ARRAY, BOPE_NONE, NULL, 0, 0, 0, 0, "io/console" },
  { TY_IO, "winsize=",       1,   1, BF_ANY, TY_INT_ARRAY, BOPE_IO_SET_WINSIZE, NULL, 0, 0, 0, 0, "io/console" },
  { TY_IO, "winsize=",       0, 127, BF_ANY, TY_INT_ARRAY, BOPE_NONE, NULL, 0, 0, 0, 0, "io/console" },

  /* Regexp: result kinds; emission stays in emit_call_body. */
  { TY_REGEX, "match?",          0, 127, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "===",             0, 127, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "match",           0, 127, BF_REQUIRED, TY_POLY,          BOPE_NONE },  /* the block's value, nil on a miss (#3642) */
  { TY_REGEX, "match",           0, 127, BF_NONE,     TY_MATCHDATA,     BOPE_NONE },
  { TY_REGEX, "=~",              0, 127, BF_ANY,      TY_POLY,          BOPE_NONE },
  { TY_REGEX, "~",               0,   0, BF_ANY,      TY_POLY,          BOPE_NONE },  /* ~ /re/ is /re/ =~ $_ */
  { TY_REGEX, "source",          0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_re_source_str((void *)($r))", 0 },
  { TY_REGEX, "source",          0, 127, BF_ANY,      TY_STRING,        BOPE_NONE },
  { TY_REGEX, "inspect",         0, 127, BF_ANY,      TY_STRING,        BOPE_NONE },
  { TY_REGEX, "to_s",            0, 127, BF_ANY,      TY_STRING,        BOPE_NONE },
  { TY_REGEX, "names",           0,   0, BF_ANY,      TY_STR_ARRAY,  BOPE_TEMPLATE, "sp_Regexp_names((void *)($r))", 0 },
  { TY_REGEX, "names",           0, 127, BF_ANY,      TY_STR_ARRAY,     BOPE_NONE },
  { TY_REGEX, "named_captures",  0,   0, BF_ANY,      TY_STR_POLY_HASH, BOPE_TEMPLATE, "({ const void *_t$t = (const void *)($r); sp_StrPolyHash *_t$u = sp_StrPolyHash_new(); SP_GC_ROOT(_t$u); int _n$v = re_num_named((const mrb_regexp_pattern *)_t$t); for (int _t$v = 0; _t$v < _n$v; _t$v++) { int _g$v = 0; const char *_nm$v = sp_str_dup_external(re_named_name((const mrb_regexp_pattern *)_t$t, _t$v, &_g$v)); SP_GC_ROOT_STR(_nm$v); if (_nm$v) { sp_RbVal _cur$v = sp_StrPolyHash_get(_t$u, _nm$v); sp_IntArray *_ia$v; if (_cur$v.tag == SP_TAG_NIL) { _ia$v = sp_IntArray_new(); sp_StrPolyHash_set(_t$u, _nm$v, sp_box_int_array(_ia$v)); }\nelse _ia$v = (sp_IntArray *)_cur$v.v.p; sp_IntArray_push(_ia$v, _g$v); } } _t$u; })", 0 },
  { TY_REGEX, "named_captures",  0, 127, BF_ANY,      TY_STR_POLY_HASH, BOPE_NONE },  /* {name => [group indices]} */
  { TY_REGEX, "freeze",          0,   0, BF_ANY,      TY_REGEX,      BOPE_TEMPLATE, "sp_re_freeze($r)", 0, 0, 0, 1 },
  { TY_REGEX, "freeze",          0, 127, BF_ANY,      TY_REGEX,         BOPE_NONE },
  { TY_REGEX, "dup",             0,   0, BF_ANY,      TY_REGEX,      BOPE_TEMPLATE, "$r", 0 },
  { TY_REGEX, "dup",             0, 127, BF_ANY,      TY_REGEX,         BOPE_NONE },
  { TY_REGEX, "clone",           0,   0, BF_ANY,      TY_REGEX,      BOPE_TEMPLATE, "$r", 0, 0, BOPF_KEYWORDS },
  { TY_REGEX, "clone",           0, 127, BF_ANY,      TY_REGEX,         BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_REGEX, "itself",          0,   0, BF_ANY,      TY_REGEX,      BOPE_TEMPLATE, "$r", 0 },
  { TY_REGEX, "itself",          0, 127, BF_ANY,      TY_REGEX,         BOPE_NONE },
  { TY_REGEX, "frozen?",         0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_re_frozen($r)", 0 },
  { TY_REGEX, "frozen?",         0, 127, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "fixed_encoding?", 0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_re_fixed_encoding_p((void *)($r))", 0 },
  { TY_REGEX, "fixed_encoding?", 0, 127, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "casefold?",       0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_re_casefold_p((void *)($r))", 0 },
  { TY_REGEX, "casefold?",       0, 127, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "==",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(sp_re_eq((void *)($r), (void *)($e0)))", BOP_K(TY_REGEX) },
  { TY_REGEX, "==",              1,   1, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "!=",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(!sp_re_eq((void *)($r), (void *)($e0)))", BOP_K(TY_REGEX) },
  { TY_REGEX, "!=",              1,   1, BF_ANY,      TY_BOOL,          BOPE_NONE },
  { TY_REGEX, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void *)($r) == (void *)($e0))", BOP_K(TY_REGEX) },
  { TY_REGEX, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ const void *_t$T = $r; sp_poly_equal(sp_box_nullable_obj((void *)_t$T, SP_BUILTIN_REGEX), $b0); })", 0 },
  { TY_REGEX, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_re_eq((void *)($r), (void *)($e0))", BOP_K(TY_REGEX) },
  { TY_REGEX, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ const void *_t$T = $r; sp_poly_eql_strict(sp_box_nullable_obj((void *)_t$T, SP_BUILTIN_REGEX), $b0); })", 0 },
  { TY_REGEX, "encoding",        0,   0, BF_ANY,      TY_POLY,       BOPE_TEMPLATE, "sp_re_encoding_box((void *)($r))", 0 },
  { TY_REGEX, "encoding",        0, 127, BF_ANY,      TY_POLY,          BOPE_NONE },  /* a boxed Encoding */
  { TY_REGEX, "options",         0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_re_options((void *)($r))", 0 },
  { TY_REGEX, "options",         0, 127, BF_ANY,      TY_INT,           BOPE_NONE },
  { TY_REGEX, "timeout",         0,   0, BF_ANY,      TY_POLY,       BOPE_TEMPLATE, "((void)($r), sp_box_nil())", 0 },
  { TY_REGEX, "timeout",         0, 127, BF_ANY,      TY_POLY,          BOPE_NONE },  /* nil: no per-instance timeout */
  { TY_REGEX, "hash",            0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "(sp_int)sp_re_hash((void *)($r))", 0 },

  /* Symbol: <=> and casecmp/casecmp? are typed by the operand (nil for a
     non-Symbol). */
  { TY_SYMBOL, "to_s",            0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_sym_to_s_new($r)", 0, 0, BOPF_RET_HANDLE },
  { TY_SYMBOL, "id2name",         0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_sym_to_s_new($r)", 0, 0, BOPF_RET_HANDLE },
  { TY_SYMBOL, "name",            0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_sym_name_str($r)", 0 },
  { TY_SYMBOL, "inspect",         0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_sym_inspect($r)", 0 },
  { TY_SYMBOL, "upcase",          0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "sp_sym_intern(sp_str_upcase$C(sp_sym_to_s($r)))", 0 },
  { TY_SYMBOL, "downcase",        0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "sp_sym_intern(sp_str_downcase$C(sp_sym_to_s($r)))", 0 },
  { TY_SYMBOL, "capitalize",      0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "sp_sym_intern(sp_str_capitalize$C(sp_sym_to_s($r)))", 0 },
  { TY_SYMBOL, "swapcase",        0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "sp_sym_intern(sp_str_swapcase$C(sp_sym_to_s($r)))", 0 },
  { TY_SYMBOL, "to_sym",          0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "$r", 0 },
  { TY_SYMBOL, "intern",          0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "$r", 0 },
  { TY_SYMBOL, "itself",          0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "$r", 0 },
  { TY_SYMBOL, "dup",             0,   0, BF_ANY,      TY_SYMBOL,     BOPE_NONE },
  { TY_SYMBOL, "clone",           0,   0, BF_ANY,      TY_SYMBOL,     BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_SYMBOL, "freeze",          0,   0, BF_ANY,      TY_SYMBOL,     BOPE_NONE },
  { TY_SYMBOL, "succ",            0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "sp_sym_intern(sp_str_succ(sp_sym_to_s($r)))", 0 },
  { TY_SYMBOL, "next",            0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "sp_sym_intern(sp_str_succ(sp_sym_to_s($r)))", 0 },
  { TY_SYMBOL, "length",          0, 127, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_length(sp_sym_to_s($r))", 0 },
  { TY_SYMBOL, "size",            0, 127, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_length(sp_sym_to_s($r))", 0 },
  { TY_SYMBOL, "empty?",          0, 127, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(strlen(sp_sym_to_s($r)) == 0)", 0 },
  { TY_SYMBOL, "==",              1, 127, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "($r == $e0)", 0 },
  { TY_SYMBOL, "==",          0, 127, BF_ANY, TY_BOOL,    BOPE_NONE },
  { TY_SYMBOL, "!=",              1, 127, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(!($r == $e0))", 0 },
  { TY_SYMBOL, "!=",          0, 127, BF_ANY, TY_BOOL,    BOPE_NONE },
  /* Symbol#eql? and #equal? are identity: another Symbol by its id, a boxed
     value by its tag and id, any other kind never */
  { TY_SYMBOL, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "($r == $e0)", BOP_K(TY_SYMBOL) },
  { TY_SYMBOL, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_sym _t$t = $r; sp_RbVal _t$u = $b0; (sp_bool)(_t$u.tag == SP_TAG_SYM && (sp_sym)_t$u.v.i == _t$t); })", BOP_K(TY_POLY) },
  { TY_SYMBOL, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (void)($b0), (sp_bool)0)", 0 },
  { TY_SYMBOL, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "($r == $e0)", BOP_K(TY_SYMBOL) },
  { TY_SYMBOL, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_sym _t$t = $r; sp_RbVal _t$u = $b0; (sp_bool)(_t$u.tag == SP_TAG_SYM && (sp_sym)_t$u.v.i == _t$t); })", BOP_K(TY_POLY) },
  { TY_SYMBOL, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (void)($b0), (sp_bool)0)", 0 },
  { TY_SYMBOL, "[]",              2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_sub_range(sp_sym_to_s($r), $i0, $i1)", 0, 0, BOPF_MAY_NIL },
  { TY_SYMBOL, "[]",          1,   2, BF_ANY, TY_STRING,  BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_SYMBOL, "slice",           2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_sub_range(sp_sym_to_s($r), $i0, $i1)", 0, 0, BOPF_MAY_NIL },
  { TY_SYMBOL, "slice",       1,   2, BF_ANY, TY_STRING,  BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_SYMBOL, "start_with?",     1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_start_with(sp_sym_to_s($r), $s0)", BOP_K(TY_STRING) | BOP_K(TY_POLY) },
  { TY_SYMBOL, "start_with?", 1,   1, BF_ANY, TY_BOOL,    BOPE_NONE },
  { TY_SYMBOL, "end_with?",       1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_end_with(sp_sym_to_s($r), $s0)", BOP_K(TY_STRING) | BOP_K(TY_POLY) },
  { TY_SYMBOL, "end_with?",   1,   1, BF_ANY, TY_BOOL,    BOPE_NONE },
  { TY_SYMBOL, "match?",      1,   1, BF_ANY, TY_BOOL,    BOPE_NONE },
  /* Comparable#clamp between Symbols: the receiver or the nearer bound, by
     the names' order, a Symbol either way; bounds out of order raise. The
     between? rewrite reads Symbols as their names (desugar_symbol_string_methods),
     which would answer a String here, so clamp has its own row. */
  { TY_SYMBOL, "clamp",           2,   2, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE,
    "({ sp_sym _t$t = $r; sp_sym _t$u = $e0; sp_sym _t$v = $e1;"
    " if (sp_str_cmp_bytes(sp_sym_to_s(_t$u), sp_sym_to_s(_t$v)) > 0)"
    " sp_raise_cls(\"ArgumentError\", \"min argument must be less than or equal to max argument\");"
    " sp_str_cmp_bytes(sp_sym_to_s(_t$t), sp_sym_to_s(_t$u)) < 0 ? _t$u :"
    " (sp_str_cmp_bytes(sp_sym_to_s(_t$t), sp_sym_to_s(_t$v)) > 0 ? _t$v : _t$t); })",
    BOP_K(TY_SYMBOL), BOP_K(TY_SYMBOL) },
  /* Comparable against an operand that is not a Symbol (a String, a number,
     nil, or one known only at run time): the boxed compare, which orders
     Symbols by name and raises "comparison of Symbol with ... failed" for
     anything else. Symbol operands never reach these: the rewrite reads both
     sides as names first (desugar_symbol_string_methods). The answer of
     clamp is the receiver or a bound, a Symbol either way. */
  { TY_SYMBOL, "clamp",           2,   2, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_sym($r); sp_RbVal _t$u = $b0; SP_GC_ROOT_RBVAL(_t$u); sp_RbVal _t$v = $b1;"
    " SP_GC_ROOT_RBVAL(_t$v); (sp_sym)sp_obj_clamp(_t$t, _t$u, _t$v).v.i; })", 0 },
  { TY_SYMBOL, "clamp",           1,   1, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_sym($r); (sp_sym)sp_poly_clamp_range_box(_t$t, $b0).v.i; })", 0 },
  { TY_SYMBOL, "<",               1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_sym($r); sp_poly_lt(_t$t, $b0); })", 0 },
  { TY_SYMBOL, "<=",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_sym($r); sp_poly_le(_t$t, $b0); })", 0 },
  { TY_SYMBOL, ">",               1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_sym($r); sp_poly_gt(_t$t, $b0); })", 0 },
  { TY_SYMBOL, ">=",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE,
    "({ sp_RbVal _t$t = sp_box_sym($r); sp_poly_ge(_t$t, $b0); })", 0 },
  { TY_SYMBOL, "casecmp",       1,   1, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_casecmp(sp_sym_to_s($r), sp_sym_to_s($e0))", BOP_K(TY_SYMBOL) },
  /* (a boxed operand is a Symbol, which compares, or another kind, nil, only at run time) */
  { TY_SYMBOL, "casecmp",         1,   1, BF_ANY,      TY_POLY,       BOPE_TEMPLATE, "sp_poly_casecmp(sp_box_sym($r), $b0, 0)", BOP_K(TY_POLY) },
  { TY_SYMBOL, "casecmp",         1,   1, BF_ANY,      TY_NIL,        BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0 },
  { TY_SYMBOL, "casecmp?",        1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_casecmp_p(sp_sym_to_s($r), sp_sym_to_s($e0))", BOP_K(TY_SYMBOL) },
  { TY_SYMBOL, "casecmp?",        1,   1, BF_ANY,      TY_POLY,       BOPE_TEMPLATE, "sp_poly_casecmp(sp_box_sym($r), $b0, 1)", BOP_K(TY_POLY) },
  { TY_SYMBOL, "casecmp?",        1,   1, BF_ANY,      TY_NIL,        BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0 },

  /* Method and Proc: the result kinds read off the name and arity.
     call/()/[] (the target's or the proc's return), bind_call, receiver,
     composition (<< / >>) and Proc identity against a Proc are typed in
     infer_call_inner; Proc#=== is emitted with call. */
  { TY_METHOD, "to_proc",         0,   0, BF_ANY, TY_PROC,       BOPE_METHOD_TO_PROC },
  { TY_METHOD, "original_name",   0,   0, BF_ANY, TY_SYMBOL,     BOPE_METHOD_ORIGINAL_NAME },  /* reflection (#3247) */
  { TY_METHOD, "name",            0,   0, BF_ANY, TY_SYMBOL,     BOPE_METHOD_NAME },
  { TY_METHOD, "parameters",      0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_METHOD_PARAMETERS, 0, 0, 0, 0, 1 },  /* stage 1: after the reflection arm */
  { TY_METHOD, "source_location", 0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_METHOD_SOURCE_LOCATION, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_METHOD, "dup",             0,   0, BF_ANY,      TY_METHOD,     BOPE_TEMPLATE, "$r", 0 },
  { TY_METHOD, "clone",           0,   0, BF_ANY,      TY_METHOD,     BOPE_TEMPLATE, "$r", 0, 0, BOPF_KEYWORDS },
  { TY_METHOD, "unbind",          0,   0, BF_ANY, TY_METHOD,     BOPE_METHOD_UNBIND },
  { TY_METHOD, "super_method",    0,   0, BF_ANY, TY_METHOD,     BOPE_METHOD_SUPER_METHOD },
  { TY_METHOD, "inspect",         0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_method_desc_cstr($r)", 0 },
  { TY_METHOD, "to_s",            0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_method_desc_cstr($r)", 0 },
  { TY_METHOD, "box",             0,   0, BF_ANY,      TY_NIL,        BOPE_TEMPLATE, "((void)($r), sp_box_nil())", 0 },  /* namespace-less: never boxed */
  { TY_METHOD, "owner",           0,   0, BF_ANY, TY_CLASS,      BOPE_METHOD_OWNER },  /* #2701 */
  { TY_METHOD, "receiver",        0,   0, BF_ANY, TY_UNKNOWN,    BOPE_METHOD_RECEIVER, NULL, 0, 0, BOPF_INFERRED },  /* typed by infer_method_proc_call (#2701) */
  { TY_METHOD, "arity",           0,   0, BF_ANY, TY_INT,        BOPE_METHOD_ARITY },
  { TY_METHOD, "==",              1,   1, BF_ANY, TY_BOOL,       BOPE_NONE },
  { TY_METHOD, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_bm_same($r, $e0)", BOP_K(TY_METHOD) },
  { TY_METHOD, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ sp_BoundMethod *_t$T = $r; SP_GC_ROOT(_t$T); sp_poly_eql_strict(sp_box_nullable_obj((void *)_t$T, SP_BUILTIN_METHOD), $b0); })", 0 },
  { TY_METHOD, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void *)($r) == (void *)($e0))", BOP_K(TY_METHOD) },  /* object identity: two Methods of one method are == but not equal? */
  /* (any other argument may hold this very object in a box, or be nil beside a slot that is) */
  { TY_METHOD, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ sp_BoundMethod *_t$T = $r; SP_GC_ROOT(_t$T); sp_poly_equal(sp_box_nullable_obj((void *)_t$T, SP_BUILTIN_METHOD), $b0); })", 0 },
  { TY_METHOD, "bind",            1,   1, BF_ANY, TY_METHOD,     BOPE_METHOD_BIND },  /* #2676 */
  { TY_PROC,   "to_proc",         0,   0, BF_ANY, TY_PROC,       BOPE_TEMPLATE, "$r", 0 },  /* self (#3687) */
  { TY_PROC,   "===",             1,   1, BF_ANY, TY_POLY,       BOPE_NONE },  /* the proc's value, boxed (#3818) */
  { TY_PROC,   "parameters",      0,   1, BF_ANY, TY_POLY_ARRAY, BOPE_PROC_PARAMETERS, NULL, 0, 0, BOPF_KEYWORDS },  /* parameters(lambda:) is the same shape */
  { TY_PROC, "arity",           0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_proc_arity($r)", 0 },
  { TY_PROC, "lambda?",         0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_proc_lambda_p($r)", 0 },
  { TY_PROC, "frozen?",         0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(($r)->frozen)", 0 },
  { TY_PROC,   "source_location", 0,   0, BF_ANY, TY_POLY_ARRAY, BOPE_PROC_SOURCE_LOCATION, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_PROC, "inspect",         0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_proc_inspect($r)", 0 },
  { TY_PROC, "to_s",            0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_proc_to_s($r)", 0 },
  { TY_PROC, "freeze",          0,   0, BF_ANY,      TY_PROC,       BOPE_TEMPLATE, "({ sp_Proc *_t$t = $r; _t$t->frozen = TRUE; _t$t; })", 0 },
  { TY_PROC, "dup",             0,   0, BF_ANY,      TY_PROC,       BOPE_TEMPLATE, "sp_proc_dup($r, 0)", 0 },
  { TY_PROC, "clone",           0,   0, BF_ANY,      TY_PROC,       BOPE_TEMPLATE, "sp_proc_dup($r, 1)", 0, 0, BOPF_KEYWORDS },
  { TY_PROC, "itself",          0,   0, BF_ANY,      TY_PROC,       BOPE_TEMPLATE, "$r", 0 },
  { TY_PROC, "equal?",          1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(($r) == ($e0))", BOP_K(TY_PROC) },
  { TY_PROC, "equal?",         1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ sp_Proc *_t$T = $r; SP_GC_ROOT(_t$T); sp_poly_equal(sp_box_nullable_obj((void *)_t$T, SP_BUILTIN_PROC), $b0); })", 0 },
  { TY_PROC, "eql?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(sp_proc_root($r) == sp_proc_root($e0))", BOP_K(TY_PROC) },
  { TY_PROC, "eql?",           1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ sp_Proc *_t$T = $r; SP_GC_ROOT(_t$T); sp_poly_eql_strict(sp_box_nullable_obj((void *)_t$T, SP_BUILTIN_PROC), $b0); })", 0 },
  { TY_PROC, "==",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(sp_proc_root($r) == sp_proc_root($e0))", BOP_K(TY_PROC) },

  /* Module (sp_Class). include?(mod): mod must be a Module, a Class is a
     TypeError; true when mod is a proper ancestor of the receiver (#2674).
     $T is the receiver's temp, taken by the family (or the boxed dispatch)
     before its arms. Any other argument is answered elsewhere, still a
     bool. */
  { TY_CLASS, "include?",        1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ sp_Class _cl$T = $r; sp_Class _cl$t = $e0; if (!sp_class_is_module_val(_cl$t)) sp_raise_cls(\"TypeError\", \"wrong argument type Class (expected Module)\"); !sp_class_eq(_cl$T, _cl$t) && sp_class_le(_cl$T, _cl$t); })", BOP_K(TY_CLASS) },
  /* (a boxed argument, a module that may be nil: a value that is no class is the TypeError naming its class) */
  { TY_CLASS, "include?",        1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ sp_Class _cl$T = $r; sp_RbVal _cv$t = $e0; if (_cv$t.tag != SP_TAG_CLASS) sp_raise_cls(\"TypeError\", sp_sprintf(\"wrong argument type %s (expected Module)\", sp_convert_src_name(_cv$t))); sp_Class _cl$t = sp_unbox_class(_cv$t); if (!sp_class_is_module_val(_cl$t)) sp_raise_cls(\"TypeError\", \"wrong argument type Class (expected Module)\"); !sp_class_eq(_cl$T, _cl$t) && sp_class_le(_cl$T, _cl$t); })", BOP_K(TY_POLY) },
  { TY_CLASS, "include?",        1,   1, BF_ANY,      TY_BOOL,       BOPE_NONE },
  /* Class#inherited and Module's method_added, singleton_method_added,
     method_undefined and singleton_method_undefined: private no-ops
     answering nil (inherited is Class's alone). A call of one
     on a class the program defines no such hook for, which a class made or a
     method added fires where the record cannot tell whether the program
     does (lr_fire_inherited, elab_fire_after), reaches this. */
  { TY_CLASS, "inherited", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE | BOPF_CLASS_ONLY },
  { TY_CLASS, "method_added", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE },
  /* Module#included, #extended and #prepended: a mixin's event fires them
     where the record cannot tell whether the program's hook is there
     (lr_fire_mixin) */
  { TY_CLASS, "included", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE },
  { TY_CLASS, "extended", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE },
  { TY_CLASS, "prepended", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE },
  { TY_CLASS, "singleton_method_added", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE | BOPF_BASIC_OBJECT },
  { TY_CLASS, "method_removed", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE },
  { TY_CLASS, "method_undefined", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE },
  { TY_CLASS, "singleton_method_removed", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE | BOPF_BASIC_OBJECT },
  { TY_CLASS, "singleton_method_undefined", 1, 1, BF_ANY, TY_NIL, BOPE_TEMPLATE, "((void)($r), (void)($e0), 0)", 0, 0, BOPF_PRIVATE | BOPF_BASIC_OBJECT },
  /* ...name, to_s and inspect, which every class and module answers on
     itself: the facts a version entry's else arm reads (the builtin runs
     where no version of the program's runs yet); typed and emitted
     elsewhere. */
  { TY_CLASS, "name",            0,   0, BF_NONE,     TY_UNKNOWN,    BOPE_NONE },
  { TY_CLASS, "to_s",            0,   0, BF_NONE,     TY_UNKNOWN,    BOPE_NONE },
  { TY_CLASS, "inspect",         0,   0, BF_NONE,     TY_UNKNOWN,    BOPE_NONE },

  /* Integer and Float: the result kinds read off the name, arity and block
     form. pow, clamp, coerce, Float#fdiv(Complex), Float <=> Rational,
     Float#floor/ceil/round/truncate and the promote-mode widening read the
     operands and stay in infer_call_inner. */
  /* Integer: the arms that read only the receiver (rendered once, possibly
     behind the nullable-Integer guard) and the arguments */
  /* a receiver that can be nil answers as nil does: "" / "nil" / 0.0 / 0 */
  { TY_INT,   "to_s",        0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_int_opt_to_s($N)" },
  { TY_INT,   "inspect",     0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_int_opt_inspect($N)" },
  { TY_INT,   "to_f",        0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "({ sp_oint _t$t = $N; _t$t.nil ? SP_FLT(0.0) : (sp_float)_t$t.v; })", 0, 0, BOPF_NO_RAISE },  /* #4070 */
  { TY_INT,   "to_i",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "({ sp_oint _t$t = $N; _t$t.nil ? (sp_int)0 : _t$t.v; })", 0, 0, BOPF_NO_RAISE },
  { TY_INT,   "abs",         0, 127, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_int_abs($r)" },
  /* -@ itself dup clone freeze answer the receiver's own value, which
     nothing emits a call for: the rows state its kind */
  { TY_INT,   "-@",          0,   0, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "itself",      0,   0, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "dup",         0,   0, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "clone",       0,   0, BF_ANY,      TY_INT,         BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_INT,   "freeze",      0,   0, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "size",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "((void)($r), (sp_int)sizeof(sp_int))" },
  /* Numeric#singleton_method_added is public, and an Integer or a Float
     answers it with a TypeError: no singleton can be defined on one. The
     name is converted first, as rb_to_id converts it: a Symbol, a String
     or an object's #to_str (sp_poly_check_str), any other value CRuby's
     TypeError naming it. A block is ignored, as CRuby ignores it. The nil
     kind keeps the raise's slot valid. */
  { TY_INT,   "singleton_method_added", 1, 1, BF_ANY,  TY_NIL, BOPE_TEMPLATE, "((void)($r), ({ sp_RbVal _t$t = $b0; SP_GC_ROOT_RBVAL(_t$t); if (_t$t.tag != SP_TAG_SYM && !sp_poly_check_str(_t$t)) sp_raise_cls(\"TypeError\", sp_sprintf(\"%s is not a symbol nor a string\", sp_poly_inspect(_t$t))); }), sp_raise_cls(\"TypeError\", \"can't define singleton\"), $<sp_oint_nil()$>)" },
  { TY_INT,   "to_int",      1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "ord",         1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "infinite?",   1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "((void)($r), sp_oint_nil())" },
  { TY_INT,   "abs2",        1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "({ sp_int _t$t = ($r); sp_int_mul(_t$t, _t$t); })" },
  { TY_INT,   "real",        1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "imaginary",   1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_INT,   "imag",        1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_INT,   "conj",        1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "conjugate",   1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "arg",         1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "(($r) < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_INT,   "angle",       1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "(($r) < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_INT,   "phase",       1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "(($r) < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_INT,   "nonzero?",    1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "({ sp_int _t$t = ($r); _t$t == 0 ? sp_oint_nil() : sp_oint_of(_t$t); })" },
  { TY_INT,   "ceil",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "ceil",        1,   2, BF_ANY,      TY_INT,         BOPE_INT_ROUND, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "ceil",        0, 127, BF_ANY,      TY_INT,         BOPE_NONE },  /* no precision: self */
  { TY_INT,   "floor",       0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "floor",       1,   2, BF_ANY,      TY_INT,         BOPE_INT_ROUND, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "floor",       0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "round",       0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)", 0, 0, BOPF_KEYWORDS },
  { TY_INT,   "round",       1,   2, BF_ANY,      TY_INT,         BOPE_INT_ROUND, NULL, 0, 0, BOPF_KEYWORDS | BOPF_INFERRED },
  { TY_INT,   "round",       0, 127, BF_ANY,      TY_INT,         BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_INT,   "truncate",    0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "truncate",    1,   2, BF_ANY,      TY_INT,         BOPE_INT_ROUND, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "truncate",    0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "divmod",      1,   1, BF_ANY,      TY_INT_ARRAY,   BOPE_INT_DIVMOD, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "allbits?",    1,   1, BF_ANY,      TY_BOOL,        BOPE_INT_BITS, "0", 0, 0, BOPF_INFERRED },
  { TY_INT,   "anybits?",    1,   1, BF_ANY,      TY_BOOL,        BOPE_INT_BITS, "1", 0, 0, BOPF_INFERRED },
  { TY_INT,   "nobits?",     1,   1, BF_ANY,      TY_BOOL,        BOPE_INT_BITS, "2", 0, 0, BOPF_INFERRED },
  { TY_INT,   "even?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) % 2 == 0)", 0, 0, BOPF_NO_RAISE },
  { TY_INT,   "odd?",        0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) % 2 != 0)", 0, 0, BOPF_NO_RAISE },
  { TY_INT,   "zero?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) == 0)", 0, 0, BOPF_NO_RAISE },
  { TY_INT,   "positive?",   0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) > 0)", 0, 0, BOPF_NO_RAISE },
  { TY_INT,   "negative?",   0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) < 0)", 0, 0, BOPF_NO_RAISE },
  { TY_INT, "+@", 0, 0, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { TY_INT, "~", 0, 0, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { TY_INT, "==", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_INT, "!=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_INT, "<", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_INT, ">", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_INT, "<=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_INT, ">=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_INT, "<=>", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_NO_RAISE },
  { TY_INT, "&", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_NO_RAISE },
  { TY_INT, "|", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_NO_RAISE },
  { TY_INT, "^", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_NO_RAISE },
  { TY_INT, "+", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_FLOAT), 0, BOPF_NO_RAISE },
  { TY_INT, "-", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_FLOAT), 0, BOPF_NO_RAISE },
  { TY_INT, "*", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_FLOAT), 0, BOPF_NO_RAISE },
  { TY_INT, "/", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOP_K(TY_FLOAT), 0, BOPF_NO_RAISE },
  { TY_INT,   "integer?",    0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void)($r), TRUE)" },
  { TY_INT,   "finite?",     0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void)($r), TRUE)" },
  { TY_INT,   "real?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void)($r), TRUE)" },
  { TY_INT,   "infinite?",   0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "((void)($r), sp_oint_nil())" },  /* always nil (an sp_oint) */
  { TY_INT,   "abs2",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "({ sp_int _t$t = ($r); sp_int_mul(_t$t, _t$t); })" },  /* the Complex projection (#2328) */
  { TY_INT,   "real",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "imaginary",   0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_INT,   "imag",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "((void)($r), 0)" },
  { TY_INT,   "conj",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "conjugate",   0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "i",           0,   0, BF_ANY,      TY_COMPLEX,     BOPE_TEMPLATE, "sp_complex_ii(0, ($r))" },
  { TY_INT,   "to_c",        0,   0, BF_ANY,      TY_COMPLEX,     BOPE_NONE },
  { TY_INT,   "arg",         0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "(($r) < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },  /* Integer 0 or Float PI */
  { TY_INT,   "angle",       0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "(($r) < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_INT,   "phase",       0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "(($r) < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0))" },
  { TY_INT,   "rect",        0,   0, BF_ANY,      TY_INT_ARRAY,   BOPE_TEMPLATE, "({ sp_IntArray *_t$t = sp_IntArray_new(); SP_GC_ROOT(_t$t); sp_IntArray_push(_t$t, ($r)); sp_IntArray_push(_t$t, 0); _t$t; })" },
  { TY_INT,   "rectangular", 0,   0, BF_ANY,      TY_INT_ARRAY,   BOPE_TEMPLATE, "({ sp_IntArray *_t$t = sp_IntArray_new(); SP_GC_ROOT(_t$t); sp_IntArray_push(_t$t, ($r)); sp_IntArray_push(_t$t, 0); _t$t; })" },
  { TY_INT,   "polar",       0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "({ sp_int _t$u = ($r); sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t); sp_PolyArray_push(_t$t, sp_box_int(sp_int_abs(_t$u))); sp_PolyArray_push(_t$t, _t$u < 0 ? sp_box_float(3.141592653589793) : sp_box_int(0)); _t$t; })" },
  { TY_INT,   "ord",         0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "to_int",      0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "($r)" },
  { TY_INT,   "pred",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_int_sub(($r), 1)" },
  { TY_INT,   "succ",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_int_add(($r), 1)" },
  { TY_INT,   "next",        0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_int_add(($r), 1)" },
  { TY_INT,   "numerator",   0,   0, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "denominator", 0,   0, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "bit_length",  0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_int_bit_length($r)" },
  { TY_INT,   "magnitude",   0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_int_abs($r)" },  /* an alias of abs, down to its overflow */
  { TY_INT,   "nonzero?",    0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "({ sp_int _t$t = ($r); _t$t == 0 ? sp_oint_nil() : sp_oint_of(_t$t); })" },  /* self or nil (an sp_oint) */
  { TY_INT,   "ceildiv",     1,   1, BF_ANY,      TY_INT,         BOPE_INT_CEILDIV, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "ceildiv",     1, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "to_r",        0,   0, BF_ANY,      TY_RATIONAL,    BOPE_NONE },
  { TY_INT,   "rationalize", 0,   1, BF_ANY,      TY_RATIONAL,    BOPE_NONE },
  { TY_INT,   "times",       0, 127, BF_REQUIRED, TY_INT,         BOPE_NONE },  /* with a block: self */
  { TY_INT,   "upto",        0, 127, BF_REQUIRED, TY_INT,         BOPE_NONE },
  { TY_INT,   "downto",      0, 127, BF_REQUIRED, TY_INT,         BOPE_NONE },
  { TY_INT,   "step",        0, 127, BF_REQUIRED, TY_INT,         BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_INT,   "times",       0, 127, BF_NONE,     TY_RANGE,       BOPE_NONE },  /* without one: a range-like enumerator */
  { TY_INT,   "upto",        0, 127, BF_NONE,     TY_RANGE,       BOPE_NONE },
  { TY_INT,   "downto",      0, 127, BF_NONE,     TY_RANGE,       BOPE_NONE },
  { TY_INT,   "chr",         0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_int_chr($r)" },
  { TY_INT,   "chr",         1,   1, BF_ANY,      TY_STRING,      BOPE_INT_CHR, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "chr",         0, 127, BF_ANY,      TY_STRING,      BOPE_NONE },
  { TY_INT,   "[]",          1,   2, BF_ANY,      TY_INT,         BOPE_INT_AREF, NULL, 0, 0, BOPF_INFERRED },  /* a bit, or a bit-range field */
  { TY_INT,   "fdiv",        1,   1, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE,
    "sp_int_fdiv_complex((sp_float)($r), $e0)", BOP_K(TY_COMPLEX) },
  { TY_INT,   "fdiv",        1,   1, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "((sp_float)($r) / sp_int_fdiv_operand($e0))", BOP_K(TY_POLY) },
  { TY_INT,   "fdiv",        1,   1, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "((sp_float)($r) / ($f0))" },
  { TY_INT,   "div",         1,   1, BF_ANY,      TY_INT,         BOPE_INT_DIV, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "modulo",      1,   1, BF_ANY,      TY_INT,         BOPE_INT_MODULO, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "remainder",   1,   1, BF_ANY,      TY_INT,         BOPE_INT_REMAINDER, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "gcd",         1,   1, BF_ANY,      TY_INT,         BOPE_INT_GCD_LCM, "gcd", 0, 0, BOPF_INFERRED },
  { TY_INT,   "gcd",         0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "lcm",         1,   1, BF_ANY,      TY_INT,         BOPE_INT_GCD_LCM, "lcm", 0, 0, BOPF_INFERRED },
  { TY_INT,   "lcm",         0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { TY_INT,   "gcdlcm",      1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "sp_poly_int_gcdlcm(sp_box_int($r), $b0)", BOP_K(TY_BIGINT) | BOP_K(TY_POLY), 0, BOPF_INFERRED },
  { TY_INT,   "gcdlcm",      1,   1, BF_ANY,      TY_INT_ARRAY,   BOPE_INT_GCDLCM, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "digits",      0,   0, BF_ANY,      TY_INT_ARRAY,   BOPE_TEMPLATE, "sp_int_digits($r, 10)" },
  { TY_INT,   "digits",      1,   1, BF_ANY,      TY_INT_ARRAY,   BOPE_INT_DIGITS, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "digits",      0, 127, BF_ANY,      TY_INT_ARRAY,   BOPE_NONE },  /* face-table fallback only */
  { TY_INT,   "clamp",       1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_INT_CLAMP, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "clamp",       2,   2, BF_ANY,      TY_UNKNOWN,     BOPE_INT_CLAMP, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "pow",         1,   2, BF_ANY,      TY_UNKNOWN,     BOPE_INT_POW, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "coerce",      1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_INT_COERCE, NULL, 0, 0, BOPF_INFERRED },
  { TY_INT,   "eql?",        1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_INT_EQL, "eql", 0, 0, BOPF_INFERRED },
  { TY_INT,   "equal?",      1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_INT_EQL, "equal", 0, 0, BOPF_INFERRED },
  { TY_INT,   "to_s",        1,   1, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_int_to_s_base($r, $i0)" },
  { TY_INT,   "inspect",     1,   1, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_int_to_s_base($r, $i0)" },
  /* Float: arms with no inference row of their own */
  /* a receiver that can be nil answers as nil does: "" / "nil" / 0.0 */
  { TY_FLOAT, "singleton_method_added", 1, 1, BF_ANY,  TY_NIL, BOPE_TEMPLATE, "((void)($r), ({ sp_RbVal _t$t = $b0; SP_GC_ROOT_RBVAL(_t$t); if (_t$t.tag != SP_TAG_SYM && !sp_poly_check_str(_t$t)) sp_raise_cls(\"TypeError\", sp_sprintf(\"%s is not a symbol nor a string\", sp_poly_inspect(_t$t))); }), sp_raise_cls(\"TypeError\", \"can't define singleton\"), $<sp_oint_nil()$>)" },
  { TY_FLOAT, "to_s",        0, 127, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_float_opt_to_s($N)" },
  { TY_FLOAT, "inspect",     0, 127, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_float_opt_inspect($N)" },
  { TY_FLOAT, "arg",         1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "sp_float_arg($r)" },
  { TY_FLOAT, "angle",       1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "sp_float_arg($r)" },
  { TY_FLOAT, "phase",       1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_TEMPLATE, "sp_float_arg($r)" },
  { TY_FLOAT, "arg",         0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_float_arg($r)" },  /* Integer 0, Float PI or NaN (#2316) */
  { TY_FLOAT, "angle",       0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_float_arg($r)" },
  { TY_FLOAT, "phase",       0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_float_arg($r)" },
  { TY_FLOAT, "to_c",        0,   0, BF_ANY,      TY_COMPLEX,     BOPE_NONE },
  { TY_FLOAT, "i",           0, 127, BF_ANY,      TY_COMPLEX,     BOPE_TEMPLATE, "sp_complex_new(SP_FLT(0.0), ($r), 2)" },
  { TY_FLOAT, "coerce",      1,   1, BF_ANY,      TY_FLOAT_ARRAY, BOPE_NONE },  /* [Float(other), self] */
  { TY_FLOAT, "divmod",      1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_NONE },  /* [Integer, Float] */
  { TY_FLOAT, "infinite?",   0, 127, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "({ sp_float _t$t = ($r); isinf(_t$t) ? sp_oint_of(_t$t > 0 ? 1LL : -1LL) : sp_oint_nil(); })", 0, 0, BOPF_NO_RAISE },  /* nil / 1 / -1 (an sp_oint) */
  { TY_FLOAT, "nan?",        0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(isnan($r) != 0)", 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "finite?",     0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(isfinite($r) != 0)", 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "positive?",   0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) > 0)", 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "negative?",   0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) < 0)", 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "zero?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "(($r) == SP_FLT(0.0))", 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "integer?",    0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void)($r), FALSE)" },
  { TY_FLOAT, "real?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void)($r), TRUE)" },
  { TY_FLOAT, "nonzero?",    0, 127, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "({ sp_float _t$t = ($r); _t$t != SP_FLT(0.0) ? sp_box_float(_t$t) : sp_box_nil(); })" },  /* self or nil */
  { TY_FLOAT, "div",         1,   1, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_float_div_i($r, $F0)" },
  { TY_FLOAT, "abs2",        0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "({ sp_float _t$t = ($r); _t$t * _t$t; })" },
  { TY_FLOAT, "real",        0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "($r)" },
  { TY_FLOAT, "conj",        0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "($r)" },
  { TY_FLOAT, "conjugate",   0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "($r)" },
  { TY_FLOAT, "next_float",  0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "nextafter($r, INFINITY)" },
  { TY_FLOAT, "prev_float",  0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "nextafter($r, -INFINITY)" },
  { TY_FLOAT, "abs",         0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "fabs($r)", 0, 0, BOPF_NO_RAISE },
  /* as Integer's -@ itself dup clone freeze above */
  { TY_FLOAT, "-@",          0,   0, BF_ANY,      TY_FLOAT,       BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "itself",      0,   0, BF_ANY,      TY_FLOAT,       BOPE_NONE },
  { TY_FLOAT, "dup",         0,   0, BF_ANY,      TY_FLOAT,       BOPE_NONE },
  { TY_FLOAT, "clone",       0,   0, BF_ANY,      TY_FLOAT,       BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_FLOAT, "freeze",      0,   0, BF_ANY,      TY_FLOAT,       BOPE_NONE },
  { TY_FLOAT, "magnitude",   0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "fabs($r)" },
  { TY_FLOAT, "modulo",      1,   1, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "sp_fmod($r, $F0)" },
  { TY_FLOAT, "modulo",      0, 127, BF_ANY,      TY_FLOAT,       BOPE_NONE },
  { TY_FLOAT, "remainder",   1,   1, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "sp_fremainder($r, $F0)" },
  { TY_FLOAT, "remainder",   0, 127, BF_ANY,      TY_FLOAT,       BOPE_NONE },
  { TY_FLOAT, "to_f",        0, 127, BF_ANY,      TY_FLOAT,       BOPE_TEMPLATE, "({ sp_ofloat _t$t = $N; _t$t.nil ? SP_FLT(0.0) : _t$t.v; })", 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "+@", 0, 0, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "==", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_FLOAT, "!=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_FLOAT, "+", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "-", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "*", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "/", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "<", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, ">", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, "<=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_FLOAT, ">=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_NUMERIC, 0, BOPF_NO_RAISE },
  { TY_BOOL, "==", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_BOOL, "!=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_SYMBOL, "==", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_SYMBOL, "!=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_NIL, "==", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { TY_NIL, "!=", 1, 1, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, BOPK_SCALAR5, 0, BOPF_NO_RAISE_NILOK },
  { BOP_ANY_RECV, "!", 0, 0, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE_NILOK },
  { BOP_ANY_RECV, "nil?", 0, 0, BF_ANY, TY_UNKNOWN, BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE_NILOK },
  { TY_FLOAT, "imag",        0, 127, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "((void)($r), (sp_int)0)" },
  { TY_FLOAT, "imaginary",   0, 127, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "((void)($r), (sp_int)0)" },
  { TY_FLOAT, "rect",        0, 127, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "({ sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t); sp_PolyArray_push(_t$t, sp_box_float($r)); sp_PolyArray_push(_t$t, sp_box_int(0)); _t$t; })" },
  { TY_FLOAT, "rectangular", 0, 127, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "({ sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t); sp_PolyArray_push(_t$t, sp_box_float($r)); sp_PolyArray_push(_t$t, sp_box_int(0)); _t$t; })" },
  { TY_FLOAT, "polar",       0, 127, BF_ANY,      TY_POLY_ARRAY,  BOPE_TEMPLATE, "({ sp_float _t$u = ($r); sp_PolyArray *_t$t = sp_PolyArray_new(); SP_GC_ROOT(_t$t); sp_PolyArray_push(_t$t, sp_box_float(fabs(_t$u))); sp_PolyArray_push(_t$t, sp_float_arg(_t$u)); _t$t; })" },
  { TY_FLOAT, "numerator",   0,   0, BF_ANY,      TY_POLY,        BOPE_TEMPLATE, "sp_float_to_rational($r).num" },  /* an Integer, or the non-finite Float (#3011) */
  { TY_FLOAT, "denominator", 0,   0, BF_ANY,      TY_INT,         BOPE_TEMPLATE, "sp_float_to_rational($r).den" },
  { TY_FLOAT, "to_r",        0,   0, BF_ANY,      TY_RATIONAL,    BOPE_TEMPLATE, "sp_float_to_rational($r)" },
  { TY_FLOAT, "rationalize", 0,   0, BF_ANY,      TY_RATIONAL,    BOPE_TEMPLATE, "sp_float_rationalize0($r)" },
  { TY_FLOAT, "rationalize", 1, 1, BF_ANY, TY_RATIONAL, BOPE_FLOAT_RATIONALIZE },
  { TY_FLOAT, "rationalize", 0,   1, BF_ANY,      TY_RATIONAL,    BOPE_NONE },
  { TY_FLOAT, "eql?",        1,   1, BF_ANY,      TY_BOOL,        BOPE_FLOAT_EQL, "eql", 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "equal?",      1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_EQL, "equal", 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "===",         1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_EQQ, NULL, 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "to_i",        0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_TO_I, NULL, 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "to_int",      0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_TO_I, NULL, 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "fdiv",        1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_FDIV, NULL, 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "clamp",       1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_CLAMP, NULL, 0, 0, BOPF_INFERRED },
  { TY_FLOAT, "clamp",       2,   2, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_CLAMP, NULL, BOP_K(TY_NIL) | BOP_K(TY_RATIONAL) | BOP_K(TY_BIGINT) | BOP_K(TY_POLY), 0, BOPF_INFERRED },
  { TY_FLOAT, "clamp",       2,   2, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_CLAMP, NULL, 0, BOP_K(TY_NIL) | BOP_K(TY_RATIONAL) | BOP_K(TY_BIGINT) | BOP_K(TY_POLY), BOPF_INFERRED },
  { TY_FLOAT, "clamp",       2,   2, BF_ANY,      TY_UNKNOWN,     BOPE_FLOAT_CLAMP, NULL, BOP_K(TY_INT) | BOP_K(TY_FLOAT), BOP_K(TY_INT) | BOP_K(TY_FLOAT), BOPF_INFERRED },

  /* String: the calls typed by name, arity and block form. Promote mode's
     to_i, casecmp (its operand), unpack1 (the format literal), byteindex
     (the needle), each_line and lines (the separator), scan (the pattern)
     and gsub (a blockless regexp literal) stay in infer_call_inner. The
     calls that answer the receiver carry BOPF_SELF, the bangs that answer
     it or nil BOPF_SELF_OR_NIL, the ones that answer it or a copy of it
     BOPF_SELF_CLASS (bop_answers_self). */
  { TY_STRING, "clear",           0,   0, BF_ANY,      TY_STRING,     BOPE_STRING_CLEAR, NULL, 0, 0, BOPF_SELF, 7 },  /* self (#2332) */
  { TY_STRING, "[]=",             2,   3, BF_ANY,      BOPR_ARG_LAST, BOPE_STRING_ASET, NULL, 0, 0, 0, 7 },  /* the right-hand object (#2370) */
  { TY_STRING, "clone",           1,   1, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS },  /* clone(freeze: ...) */
  /* encoding and ascii_only? read the binary tag or the bytes through a
     function that takes NULL for "": a nil receiver raises through
     sp_nil_recv_named, as bytesize and valid_encoding? raise in their own
     functions, for the slot nothing tests ahead of the call (an ivar only
     other writes fill, ivar_nil_recv_guard) */
  { TY_STRING, "encoding",        0,   0, BF_ANY,      TY_POLY,       BOPE_TEMPLATE, "sp_str_encoding_box(sp_nil_recv_named($r, \"encoding\"))", 0 },  /* an Encoding value */
  { TY_STRING, "upcase",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "downcase",        0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "capitalize",      0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "swapcase",        0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "delete_prefix",   1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_delete_prefix($r, $s0)", 0 },
  { TY_STRING, "delete_suffix",   1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_delete_suffix($r, $s0)", 0 },
  { TY_STRING, "strip",           1, 127, BF_ANY,      TY_STRING,     BOPE_STR_SET_N, NULL, 0 },
  { TY_STRING, "lstrip",          1, 127, BF_ANY,      TY_STRING,     BOPE_STR_SET_N, NULL, 0 },
  { TY_STRING, "rstrip",          1, 127, BF_ANY,      TY_STRING,     BOPE_STR_SET_N, NULL, 0 },
  { TY_STRING, "lstrip",          0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_lstrip($r)", 0 },
  { TY_STRING, "rstrip",          0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_rstrip($r)", 0 },
  { TY_STRING, "chomp",           2, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_chomp($r)", 0 },
  { TY_STRING, "chomp",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "chr",             0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "clamp",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "squeeze",         2, 127, BF_ANY,      TY_STRING,     BOPE_STR_SET_N, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "squeeze",         0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_squeeze($r)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "squeeze",         1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_squeeze_chars($r, $s0)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "squeeze",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "tr",              2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_tr($r, $s0, $s1)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "tr",              0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "tr_s",            2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_tr_s($r, $s0, $s1)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "tr_s",            0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "succ",            0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "next",            0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "delete",          2, 127, BF_ANY,      TY_STRING,     BOPE_STR_SET_N, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "delete",          1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_delete($r, $s0)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "delete",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "scan", 1, 1, BF_REQUIRED, TY_STRING, BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  /* Pattern analysis determines the result's element shape. */
  { TY_STRING, "scan", 1, 1, BF_NONE, TY_UNKNOWN, BOPE_STRING_SCAN_CHECKED, NULL, 0, 0, BOPF_INFERRED | BOPF_WALKS_RECV },  /* typed from the pattern's source (infer_string_recv_call) */
  { TY_STRING, "slice!", 1, 2, BF_ANY, TY_STRING, BOPE_STRING_SLICE, 0, 0, 0, BOPF_MAY_NIL | BOPF_WALKS_RECV, 7 },
  { TY_STRING, "slice!",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_WALKS_RECV },  /* removed part, or nil */
  { TY_STRING, "[]",              0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_STRING, "slice",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  /* an Integer or Float offset runs no program code and reads the bytes
     directly; any other argument (an object whose to_int the program
     defines, a Range of such objects, a boxed value) holds the receiver
     once ($S, the receiver first, as Ruby evaluates), and converts through
     the poly helper, which reads the bytes after the conversions -- a to_int
     may append to the receiver and retire the payload */
  { TY_STRING, "byteslice",       2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_byteslice($r, $i0, $i1)", BOP_K(TY_INT) | BOP_K(TY_FLOAT), BOP_K(TY_INT) | BOP_K(TY_FLOAT), BOPF_MAY_NIL },
  { TY_STRING, "byteslice",       2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ sp_String *_t$t = $S; SP_GC_ROOT(_t$t); sp_int _t$u = $i0; sp_int _t$v = $i1; sp_str_byteslice(sp_strbuf_read(_t$t), _t$u, _t$v); })", 0, 0, BOPF_MAY_NIL },
  { TY_STRING, "byteslice",       1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ sp_Range _t$t = sp_range_ix($e0); sp_str_byteslice_range($r, _t$t.first, _t$t.last, _t$t.excl, _t$t.nobeg, _t$t.noend); })", BOP_K(TY_RANGE) | BOP_K(TY_FLOAT_RANGE), 0, BOPF_MAY_NIL },
  { TY_STRING, "byteslice",       1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_byteslice1($r, $i0)", BOP_K(TY_INT) | BOP_K(TY_FLOAT), 0, BOPF_MAY_NIL },
  { TY_STRING, "byteslice",       1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_byteslice_poly(sp_strface_box_h($S), $b0)", 0, 0, BOPF_MAY_NIL },
  { TY_STRING, "byteslice",       0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { TY_STRING, "bytesplice",      2,   5, BF_ANY,      TY_STRING,     BOPE_STRING_BYTESPLICE, NULL, 0, 0, BOPF_SELF, 7 },
  { TY_STRING, "bytesplice",      0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { TY_STRING, "append_as_bytes", 0, BOP_ARGC_ANY, BF_ANY, TY_STRING, BOPE_STRING_APPEND_AS_BYTES, NULL, 0, 0, BOPF_SELF | BOPF_ARGV, 7 },
  { TY_STRING, "force_encoding",  0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { TY_STRING, "+@",              0,   0, BF_NONE,     TY_STRING,     BOPE_TEMPLATE, "sp_String_uplus($S)", 0, 0, BOPF_SELF_CLASS | BOPF_RET_HANDLE },
  { TY_STRING, "b",               0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_String_binary_copy($r)", 0, 0, BOPF_RET_HANDLE },
  { TY_STRING, "b",               0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "encode",          0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_encode_dflt((const char *)sp_nil_recv_named($r, \"encode\"))", 0, 0, BOPF_KEYWORDS | BOPF_WALKS_RECV },  /* the receiver, so nil raises */
  { TY_STRING, "encode",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS | BOPF_WALKS_RECV },
  { TY_STRING, "encode!",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEYWORDS | BOPF_WALKS_RECV },
  { TY_STRING, "dump",            0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_dump($r)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "undump",          0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_undump($r)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "scrub",           0,   0, BF_NONE,     TY_STRING,     BOPE_TEMPLATE, "sp_str_scrub($r, 0)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "scrub",           0,   1, BF_REQUIRED, TY_STRING,     BOPE_STRING_SCRUB_BLOCK, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "scrub",           0, 127, BF_NONE,     TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "scrub!",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "crypt",           1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_crypt($r, $s0)", 0 },
  { TY_STRING, "crypt",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  /* index: a String or a Regexp needle, both an sp_oint */
  { TY_STRING, "index",           0, 127, BF_ANY,      TY_INT,        BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "rindex",          0, 127, BF_ANY,      TY_INT,        BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "to_i",            0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { TY_STRING, "count",           2, 127, BF_ANY,      TY_INT,        BOPE_STR_SET_N, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "count",           1,   1, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_count($r, $s0)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "count",           0, 127, BF_ANY,      TY_INT,        BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "oct",             0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_oct($r)", 0 },
  { TY_STRING, "oct",             0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { TY_STRING, "hex",             0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_to_i_base(sp_nil_recv_named($r, \"hex\"), 16)", 0 },  /* to_i(16)'s function, which reads nil as "" */
  { TY_STRING, "hex",             0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { TY_STRING, "ord",             0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_ord($r)", 0 },
  { TY_STRING, "ord",             0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { TY_STRING, "bytesize",        0, 127, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_bytesize_m($r)", 0, 0, BOPF_NO_RAISE },
  { TY_STRING, "setbyte",         0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { TY_STRING, "getbyte",         0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { TY_STRING, "sum",             0,   0, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "({ const char *_t$t = $r; sp_int _t$u = 16; sp_str_sum_bits(_t$t, _t$u); })", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "sum",             1,   1, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "({ const char *_t$t = $r; sp_int _t$u = $i0; sp_str_sum_bits(_t$t, _t$u); })", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "sum",             0,   1, BF_ANY,      TY_INT,        BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "partition",       0, 127, BF_ANY,      TY_STR_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "rpartition",      0, 127, BF_ANY,      TY_STR_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  /* the value-form mutators: the post-mutation string; the no-change bang
     contract carries nil as NULL through the nullable string. gsub! with a
     pattern alone and no block is an Enumerator of the matches, as gsub's. */
  { TY_STRING, "gsub!",           1,   1, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "gsub!",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "sub!",            0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "upcase!",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "downcase!",       0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "capitalize!",     0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "swapcase!",       0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "strip!",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "lstrip!",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "rstrip!",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "chomp!",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "chop!",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "squeeze!",        0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "tr!",             0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "delete!",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "reverse!",        0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "tr_s!",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_WALKS_RECV },
  { TY_STRING, "delete_prefix!",  0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "delete_suffix!",  0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { TY_STRING, "dedup",           0,   0, BF_ANY,      TY_STRING,     BOPE_STRING_DEDUP, NULL, 0, 0, BOPF_SELF_CLASS },
  { TY_STRING, "dedup",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_CLASS },
  { TY_STRING, "succ!",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { TY_STRING, "next!",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  /* emit_call_body's arms ahead of the scalar chain: concat() (stage 1) and
     nil? (stage 2), each looked up where its arm sat */
  { TY_STRING, "concat",          0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ const char *_t$t = $r; sp_str_check_mutable(_t$t); _t$t; })", 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN, 1 },
  { TY_STRING, "nil?",            0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "(($r) == 0)", 0, 0, 0, 2 },  /* a nullable String carries nil as NULL */
  /* a splat's operands, a list whose length is known at run time: every
     one converted before the receiver changes (stage 7, where the in-place
     String rows sit) */
  { TY_STRING, "concat",          1, BOP_ARGC_ANY, BF_ANY, TY_STRING, BOPE_STRING_CONCAT_LIST, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN | BOPF_ARGV | BOPF_SPREAD, 7 },
  { TY_STRING, "concat",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },  /* self (#2309) */
  { TY_STRING, "<<",              0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { TY_STRING, "prepend",         0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ const char *_t$t = $r; sp_str_check_mutable(_t$t); _t$t; })", 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { TY_STRING, "prepend",         1, BOP_ARGC_ANY, BF_ANY, TY_STRING, BOPE_STRING_PREPEND_LIST, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN | BOPF_ARGV | BOPF_SPREAD, 7 },
  { TY_STRING, "prepend",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { TY_STRING, "insert",          2,   2, BF_ANY,      TY_STRING,     BOPE_STRING_INSERT, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN, 7 },
  { TY_STRING, "insert",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { TY_STRING, "replace",         0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { TY_STRING, "ascii_only?",     0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_ascii_only(sp_nil_recv_named($r, \"ascii_only?\"))", 0, 0, BOPF_WALKS_RECV },  /* as encoding's row */
  { TY_STRING, "ascii_only?",     0, 127, BF_ANY,      TY_BOOL,       BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "valid_encoding?", 0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_valid_encoding($r)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "valid_encoding?", 0, 127, BF_ANY,      TY_BOOL,       BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "to_f",            0,   0, BF_ANY,      TY_FLOAT,      BOPE_TEMPLATE, "sp_str_to_f_cruby($r)", 0 },
  { TY_STRING, "to_f",            0, 127, BF_ANY,      TY_FLOAT,      BOPE_NONE },
  { TY_STRING, "to_r",            0,   0, BF_ANY,      TY_RATIONAL,   BOPE_TEMPLATE, "sp_str_to_r($r)", 0 },
  { TY_STRING, "to_c",            0,   0, BF_ANY,      TY_COMPLEX,    BOPE_TEMPLATE, "sp_str_to_c($r)", 0 },
  /* intern and to_sym: sp_sym_intern_n reads a NULL name, so a nil receiver
     raises ahead of it under the name as written (sp_nil_recv_named) */
  { TY_STRING, "intern",          1, 127, BF_ANY,      TY_UNKNOWN,    BOPE_TEMPLATE, "({ const char *_t$t = sp_str_sym_name_chk(sp_nil_recv_named($r, \"intern\")); sp_sym_intern_n(_t$t, sp_str_byte_len(_t$t)); })", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "intern",          0,   0, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "({ const char *_t$t = sp_str_sym_name_chk(sp_nil_recv_named($r, \"intern\")); sp_sym_intern_n(_t$t, sp_str_byte_len(_t$t)); })", 0, 0, BOPF_WALKS_RECV },
  /* the iterators: blockless with no argument an Enumerator; with a block
     they iterate and answer the receiver */
  { TY_STRING, "each_char",       0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "each_char",       0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "each_byte",       0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "each_byte",       0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "each_codepoint",  0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "chars",           0, 127, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "chars",           0, 127, BF_ANY,      TY_STR_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "bytes",           0, 127, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "bytes",           0, 127, BF_ANY,      TY_INT_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "codepoints",      0,   0, BF_NONE,     TY_INT_ARRAY,  BOPE_TEMPLATE, "sp_str_codepoints($r)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "codepoints",      0, 127, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "codepoints",      0, 127, BF_ANY,      TY_INT_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "split",           0,   0, BF_NONE,     TY_STR_ARRAY,  BOPE_TEMPLATE, "sp_str_split_ws($r)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "split",           0, 127, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "split",           0, 127, BF_ANY,      TY_STR_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "upto",            1,   2, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* with a block: the receiver */
  { TY_STRING, "upto",            1,   2, BF_ANY,      TY_STR_ARRAY,  BOPE_NONE },  /* blockless: the materialized sequence */
  { TY_STRING, "unpack",          1,   1, BF_NONE,     TY_UNKNOWN,    BOPE_STRING_UNPACK, NULL, 0, 0, BOPF_INFERRED | BOPF_KEYWORDS | BOPF_WALKS_RECV },  /* typed from the format literal (an_unpack_lit_type) */
  { TY_STRING, "unpack",          1,   2, BF_NONE,     TY_POLY_ARRAY, BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS | BOPF_WALKS_RECV },  /* a block yields each value (desugar_unpack_block) */
  { TY_STRING, "sub",             2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_sub_str_str_hash($r, $e0, $e1)", 0, BOP_K(TY_STR_STR_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "sub",             2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_replace_hash_values($r, $e0, sp_box_obj($e1, SP_BUILTIN_STR_POLY_HASH), 0)", 0, BOP_K(TY_STR_POLY_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "sub",             2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_replace_hash_values($r, $e0, sp_box_obj($e1, SP_BUILTIN_STR_INT_HASH), 0)", 0, BOP_K(TY_STR_INT_HASH), BOPF_WALKS_RECV },
  /* (a replacement only the run types: a Hash's value for the match, or a String, sp_str_sub_v) */
  { TY_STRING, "sub",             2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_sub_v($r, $s0, $b1, 1)", BOP_K(TY_STRING), BOP_K(TY_POLY) | BOP_K(TY_SYM_POLY_HASH) | BOP_K(TY_INT_INT_HASH) | BOP_K(TY_INT_STR_HASH) | BOP_K(TY_POLY_POLY_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "sub",             2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_sub($r, $s0, $s1)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "sub",             0, 127, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "center",          1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_center($r, $i0)", 0 },
  { TY_STRING, "center",          2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_center2($r, $i0, $s1)", 0 },
  { TY_STRING, "center",          0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "ljust",           1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_ljust($r, $i0)", 0 },
  { TY_STRING, "ljust",           2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_ljust2($r, $i0, $s1)", 0 },
  { TY_STRING, "ljust",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "rjust",           1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_rjust($r, $i0)", 0 },
  { TY_STRING, "rjust",           2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_rjust2($r, $i0, $s1)", 0 },
  { TY_STRING, "rjust",           0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "*",               0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "to_sym",          0, 127, BF_ANY,      TY_SYMBOL,     BOPE_TEMPLATE, "({ const char *_t$t = sp_str_sym_name_chk(sp_nil_recv_named($r, \"to_sym\")); sp_sym_intern_n(_t$t, sp_str_byte_len(_t$t)); })", 0, 0, BOPF_WALKS_RECV },  /* as intern */
  { TY_STRING, "to_s",            0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ const char *_t$t = $r; _t$t ? _t$t : sp_str_frozen_empty; })", 0, 0, BOPF_SELF_EXACT | BOPF_BOXED },
  { TY_STRING, "to_str",          0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ const char *_t$t = $r; if (!_t$t) sp_nil_recv(\"to_str\"); _t$t; })", 0, 0, BOPF_SELF_EXACT },
  { TY_STRING, "empty?",          0, 127, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_empty_p($r)", 0, 0, BOPF_NO_RAISE },
  { TY_STRING, "include?",        1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_include($r, $s0)", 0, 0, BOPF_BOXED | BOPF_WALKS_RECV },
  { TY_STRING, "start_with?",     2, 127, BF_ANY,      TY_BOOL,       BOPE_STR_AFFIX_ANY, NULL, 0 },
  { TY_STRING, "start_with?",     0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (sp_bool)0)", 0 },
  { TY_STRING, "end_with?",       2, 127, BF_ANY,      TY_BOOL,       BOPE_STR_AFFIX_ANY, NULL, 0 },
  { TY_STRING, "end_with?",       0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), (sp_bool)0)", 0 },
  { TY_STRING, "end_with?",       1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_end_with($r, $s0)", 0 },
  { TY_STRING, "=~",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), $j0sp_raise_cls(\"TypeError\", \"type mismatch: String given\"), (sp_bool)0)", BOP_K(TY_STRING), 0, BOPF_WALKS_RECV },  /* raises; the type is the dead value's box */
  { TY_STRING, "=~",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), sp_raise_cls(\"NoMethodError\", ($e0) ? \"undefined method '=~' for true\" : \"undefined method '=~' for false\"), (sp_bool)0)", BOP_K(TY_BOOL), 0, BOPF_WALKS_RECV },  /* raises; the type is the dead value's box */
  { TY_STRING, "!~",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), $j0sp_raise_cls(\"TypeError\", \"type mismatch: String given\"), (sp_bool)0)", BOP_K(TY_STRING), 0, BOPF_WALKS_RECV },
  { TY_STRING, "!~",              1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "((void)($r), sp_raise_cls(\"NoMethodError\", ($e0) ? \"undefined method '=~' for true\" : \"undefined method '=~' for false\"), (sp_bool)0)", BOP_K(TY_BOOL), 0, BOPF_WALKS_RECV },
  { TY_STRING, "casecmp",         1,   1, BF_ANY,      TY_POLY,       BOPE_STRING_CASECMP, NULL, BOP_K(TY_POLY) },
  { TY_STRING, "casecmp?",        1,   1, BF_ANY,      TY_POLY,       BOPE_STRING_CASECMP, NULL, BOP_K(TY_POLY) },
  { TY_STRING, "casecmp",         1,   1, BF_ANY,      TY_INT,        BOPE_TEMPLATE, "sp_str_casecmp($r, $e0)", BOP_K(TY_STRING) | BOP_K(TY_UNKNOWN) },
  { TY_STRING, "casecmp?",        1,   1, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_str_casecmp_p($r, $e0)", BOP_K(TY_STRING) | BOP_K(TY_UNKNOWN) },
  { TY_STRING, "lines",           0,   2, BF_NONE,     TY_STR_ARRAY,  BOPE_STRING_LINES, NULL, 0, 0, BOPF_KEYWORDS | BOPF_WALKS_RECV },
  { TY_STRING, "lines",           0,   2, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEYWORDS | BOPF_WALKS_RECV },
  { TY_STRING, "gsub",            2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_gsub_str_str_hash($r, $e0, $e1)", 0, BOP_K(TY_STR_STR_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "gsub",            2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_replace_hash_values($r, $e0, sp_box_obj($e1, SP_BUILTIN_STR_POLY_HASH), 1)", 0, BOP_K(TY_STR_POLY_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "gsub",            2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_replace_hash_values($r, $e0, sp_box_obj($e1, SP_BUILTIN_STR_INT_HASH), 1)", 0, BOP_K(TY_STR_INT_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "gsub",            2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_sub_v($r, $s0, $b1, 0)", BOP_K(TY_STRING), BOP_K(TY_POLY) | BOP_K(TY_SYM_POLY_HASH) | BOP_K(TY_INT_INT_HASH) | BOP_K(TY_INT_STR_HASH) | BOP_K(TY_POLY_POLY_HASH), BOPF_WALKS_RECV },
  { TY_STRING, "gsub",            2,   2, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_str_gsub($r, $s0, $s1)", 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "inspect",         0, 127, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "({ const char *_t$t = $r; _t$t ? sp_str_inspect(_t$t) : SPL(\"nil\"); })", 0, 0, BOPF_BOXED | BOPF_WALKS_RECV },
  /* String: the methods no row above has, so that each has a row with its
     counts, its block rule and whether it answers the receiver. They type
     nothing: inference keeps the rules after the lookup and codegen the
     legacy chain. Each fits only calls no row above fits. */
  { TY_STRING, "%",                   1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { TY_STRING, "+",                   1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "+@",                  0,   0, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_CLASS },
  { TY_STRING, "-@",                  0,   0, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_CLASS },  /* the receiver if frozen, else a frozen copy */
  { TY_STRING, "==",                  1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "!=",                  1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "===",                 1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "eql?",                1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "<=>",                 1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "<",                   1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "<=",                  1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, ">",                   1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, ">=",                  1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "between?",            2,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { TY_STRING, "hash",                0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { TY_STRING, "length",              0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV | BOPF_NO_RAISE },
  { TY_STRING, "size",                0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV | BOPF_NO_RAISE },
  { TY_STRING, "dup",                 0,   0, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS },
  { TY_STRING, "clone",               0,   0, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS },
  { TY_STRING, "freeze",              0,   0, BF_ANY,      TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { TY_STRING, "itself",              0,   0, BF_ANY,      TY_STRING,     BOPE_NONE },
  { TY_STRING, "byteindex",           1,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "byterindex",          1,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "match",               1,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "match?",              1,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "unpack1",             1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_INFERRED | BOPF_KEYWORDS | BOPF_WALKS_RECV },  /* typed from the format literal (an_unpack1_lit_type) */
  { TY_STRING, "unicode_normalize",   0,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "unicode_normalize!",  0,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "unicode_normalized?", 0,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "each_line",           0,   2, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEYWORDS | BOPF_WALKS_RECV },  /* the walks answer the receiver */
  { TY_STRING, "each_grapheme_cluster", 0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "each_codepoint",      0,   0, BF_REQUIRED, TY_STRING,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "grapheme_clusters",   0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_WALKS_RECV },
  { TY_STRING, "each_line",           0,   1, BF_NONE,     TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS | BOPF_WALKS_RECV },  /* blockless: an Enumerator */
  { TY_STRING, "each_grapheme_cluster", 0,   0, BF_NONE,     TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },
  { TY_STRING, "grapheme_clusters",   0,   0, BF_NONE,     TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_WALKS_RECV },  /* an Array */

  /* Hash, any kind (BOP_ANY_HASH): the result kinds read off the name,
     arity and block form, some derived from the receiver's kind. []=/store,
     fetch with a default or a block, dig, a blockless sum(init),
     map/collect with a block, transform_keys/values, merge(other),
     replace and merge!/update(other) read the operands or the block, and
     stay in infer_hash_call.

     The codegen rows are emit_hash_call's arms that read only the
     receiver's variant ($H, $K), the receiver and the arguments, looked up
     at the head of its arms; the ones that branch on the variant or on an
     operand's kind are custom emitters (codegen_call_hash.c). A codegen
     row narrower than the inference row of its name answers what that row
     does; one with no inference row of its own answers what the rules
     after the lookup answered for it (all of these names are in Hash's
     builtin table, so no Object reopen answers them). replace, default=
     (typed from the operand ahead of the lookup) and to_a/entries with a
     block carry none. */
#define HASH_OR_ARRAY (BOP_K(TY_STR_INT_HASH) | BOP_K(TY_STR_STR_HASH) | BOP_K(TY_INT_INT_HASH) | \
                       BOP_K(TY_INT_STR_HASH) | BOP_K(TY_SYM_POLY_HASH) | BOP_K(TY_STR_POLY_HASH) | \
                       BOP_K(TY_POLY_POLY_HASH) | BOP_K(TY_INT_ARRAY) | BOP_K(TY_FLOAT_ARRAY) | \
                       BOP_K(TY_STR_ARRAY) | BOP_K(TY_POLY_ARRAY) | BOP_K(TY_INT_ARRAY_ARRAY) | \
                       BOP_K(TY_FLOAT_ARRAY_ARRAY) | BOP_K(TY_STR_ARRAY_ARRAY))
  { BOP_ANY_HASH, "compare_by_identity?", 0, 0, BF_ANY,  TY_BOOL,        BOPE_TEMPLATE, "sp_hash_ident_p($r)" },  /* set only on a PolyPoly or SymPoly hash (#9171) */
  { BOP_ANY_HASH, "equal?",           1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void *)($r) == (void *)($e0))", HASH_OR_ARRAY },  /* pointer identity */
  /* nil is the NULL a Hash slot holds when it can be nil (a seeded
     `Hash[...]?` answer, an ivar set later), the same object as nil */
  { BOP_ANY_HASH, "equal?",           1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "({ void *_t$t = (void *)($r); (void)($e0); (sp_bool)(_t$t == NULL); })", BOP_K(TY_NIL) },
  /* a boxed operand can hold this very Hash, or nil beside a Hash slot
     that is NULL; anything else is another object, the operand still
     evaluated for its effects */
  { BOP_ANY_HASH, "equal?",           1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "({ sp_RbVal _t$t = $b0; (sp_bool)(_t$t.tag == SP_TAG_OBJ ? _t$t.v.p == (void *)($h) : _t$t.tag == SP_TAG_NIL && !($h)); })", BOP_K(TY_POLY) },
  { BOP_ANY_HASH, "equal?",           1,   1, BF_ANY,      TY_BOOL,        BOPE_TEMPLATE, "((void)($r), (void)($e0), (sp_bool)0)" },
  { BOP_ANY_HASH, "length",           0,   0, BF_ANY,      TY_INT,         BOPE_HASH_NIL_RECV },
  { BOP_ANY_HASH, "size",             0,   0, BF_ANY,      TY_INT,         BOPE_HASH_NIL_RECV },
  { BOP_ANY_HASH, "count",            0,   0, BF_NONE,     TY_INT,         BOPE_HASH_NIL_RECV },
  { BOP_ANY_HASH, "count",            1,   1, BF_NONE,     TY_INT,         BOPE_HASH_PATTERN },  /* the pairs == the argument */
  { BOP_ANY_HASH, "empty?",           0,   0, BF_ANY,      TY_BOOL,        BOPE_HASH_NIL_RECV },
  /* blockless predicates fold on the pair count (a pair is always truthy,
     so all? is unconditionally true); with a pattern, each pair is tested */
  { BOP_ANY_HASH, "any?",             0,   0, BF_NONE,     TY_BOOL,        BOPE_TEMPLATE, "({ sp_$HHash *_t$t = $r; (_t$t && _t$t->len > 0); })" },
  { BOP_ANY_HASH, "none?",            0,   0, BF_NONE,     TY_BOOL,        BOPE_TEMPLATE, "({ sp_$HHash *_t$t = $r; (!_t$t || _t$t->len == 0); })" },
  { BOP_ANY_HASH, "all?",             0,   0, BF_NONE,     TY_BOOL,        BOPE_TEMPLATE, "({ sp_$HHash *_t$t = $r; (void)_t$t; 1; })" },
  { BOP_ANY_HASH, "one?",             0,   0, BF_NONE,     TY_BOOL,        BOPE_TEMPLATE, "({ sp_$HHash * _t$t = $r; sp_$HHash_length(_t$t) == 1; })" },  /* #2354 */
  { BOP_ANY_HASH, "any?",             1,   1, BF_NONE,     TY_BOOL,        BOPE_HASH_PATTERN },
  { BOP_ANY_HASH, "none?",            1,   1, BF_NONE,     TY_BOOL,        BOPE_HASH_PATTERN },
  { BOP_ANY_HASH, "one?",             1,   1, BF_NONE,     TY_BOOL,        BOPE_HASH_PATTERN },
  { BOP_ANY_HASH, "all?",             1,   1, BF_NONE,     TY_BOOL,        BOPE_HASH_PATTERN_ALL },
  /* the readers and copies */
  { BOP_ANY_HASH, "[]",               1,   1, BF_ANY,      BOPR_HASH_VAL,  BOPE_HASH_AREF, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "fetch",            1,   1, BF_NONE,     BOPR_HASH_VAL,  BOPE_HASH_FETCH, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "has_key?",         1,   1, BF_ANY,      TY_BOOL,        BOPE_HASH_HAS_KEY },
  { BOP_ANY_HASH, "key?",             1,   1, BF_ANY,      TY_BOOL,        BOPE_HASH_HAS_KEY },
  { BOP_ANY_HASH, "include?",         1,   1, BF_ANY,      TY_BOOL,        BOPE_HASH_HAS_KEY },
  { BOP_ANY_HASH, "member?",          1,   1, BF_ANY,      TY_BOOL,        BOPE_HASH_HAS_KEY },
  { BOP_ANY_HASH, "key",              1,   1, BF_ANY,      BOPR_HASH_KEY_OF, BOPE_HASH_KEY, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "keys",             0,   0, BF_ANY,      BOPR_HASH_KEYS, BOPE_HASH_KEYS },
  { BOP_ANY_HASH, "values",           0,   0, BF_ANY,      BOPR_HASH_VALS, BOPE_TEMPLATE, "sp_$HHash_values($r)", 0, 0, BOPF_ELEM_NIL },
  { BOP_ANY_HASH, "inspect",          0,   0, BF_ANY,      TY_STRING,      BOPE_TEMPLATE, "sp_$HHash_inspect($r)" },
  { BOP_ANY_HASH, "to_s",             0,   0, BF_ANY,      TY_STRING,      BOPE_HASH_TO_S },
  { BOP_ANY_HASH, "to_proc",          0,   0, BF_ANY,      TY_PROC,        BOPE_HASH_TO_PROC },  /* a lambda over the hash */
  { BOP_ANY_HASH, "default_proc",     0,   0, BF_NONE,     TY_PROC,        BOPE_HASH_DEFAULT_PROC, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "dup",              0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "sp_$HHash_dup($r)", 0, 0, BOPF_COPY_CLASS },
  { BOP_ANY_HASH, "clone",            0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "({ sp_$HHash *_t$t = $r; sp_$HHash *_t$u = sp_$HHash_dup(_t$t); if (_t$t && sp_gc_is_frozen(_t$t)) sp_gc_freeze(_t$u); _t$u; })", 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS },  /* the frozen flag too (#3751) */
  { BOP_ANY_HASH, "clone",            1,   1, BF_ANY,      BOPR_SELF,      BOPE_COPY_CLONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS },  /* likewise for freeze: */
  { BOP_ANY_HASH, "merge",            0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "sp_$HHash_dup($r)", 0, 0, BOPF_COPY_CLASS | BOPF_ARGS_BUILTIN },  /* a copy (#2340) */
  /* the mutators */
  { BOP_ANY_HASH, "delete",           1,   1, BF_NONE,     BOPR_HASH_VAL,  BOPE_HASH_DELETE, NULL, 0, 0, BOPF_MAY_NIL },  /* the deleted value, or nil */
  /* with a block: the deleted value or the block's, either kind, boxed by
     the arm after the lookup */
  { BOP_ANY_HASH, "delete",           1,   1, BF_REQUIRED, TY_POLY,        BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "shift",            0,   0, BF_NONE,     TY_POLY,        BOPE_HASH_SHIFT, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },  /* the first pair, or nil */
  { BOP_ANY_HASH, "replace",          1,   1, BF_ANY,      BOPR_HASH_REPLACE, BOPE_HASH_REPLACE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "default=",         1,   1, BF_ANY,      BOPR_ARG0,      BOPE_HASH_SET_DEFAULT },  /* the assigned value */
  { BOP_ANY_HASH, "merge",            2, 127, BF_REQUIRED, TY_POLY_POLY_HASH, BOPE_HASH_MERGE_SOURCES, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_ARGS_BUILTIN | BOPF_ARGV },
  { BOP_ANY_HASH, "merge!",           2, 127, BF_REQUIRED, BOPR_SELF,      BOPE_HASH_MERGE_SOURCES, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN | BOPF_ARGV },
  { BOP_ANY_HASH, "update",           2, 127, BF_REQUIRED, BOPR_SELF,      BOPE_HASH_MERGE_SOURCES, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN | BOPF_ARGV },
  { BOP_ANY_HASH, "merge!",           2, 127, BF_NONE,     BOPR_SELF,      BOPE_HASH_MERGE_BANG_MANY, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },  /* #2431 */
  { BOP_ANY_HASH, "update",           2, 127, BF_NONE,     BOPR_SELF,      BOPE_HASH_MERGE_BANG_MANY, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  /* the conversions */
  /* the [key, value] pairs; a block given is left unused */
  { BOP_ANY_HASH, "to_a",             0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_TO_A },
  { BOP_ANY_HASH, "entries",          0,   0, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_TO_A },
  { BOP_ANY_HASH, "sort",             0,   0, BF_NONE,     TY_POLY_ARRAY,  BOPE_HASH_SORT },  /* by Array#<=> over the pairs */
  { BOP_ANY_HASH, "invert",           0,   0, BF_ANY,      BOPR_HASH_INVERT, BOPE_HASH_INVERT },
  { BOP_ANY_HASH, "each",            0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },  /* blockless: an external Enumerator over the pairs */
  { BOP_ANY_HASH, "each_pair",        0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "each_key",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "each_value",       0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "each_with_index",  0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "map",              0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "collect",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "select",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "filter",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "reject",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "find",             0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "detect",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "find_all",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "flat_map",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "filter_map",       0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "sort_by",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "min_by",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "max_by",           0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "minmax_by",        0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "group_by",         0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "partition",        0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },
  { BOP_ANY_HASH, "any?",             0,   1, BF_NONE,     TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "all?",             0,   1, BF_NONE,     TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "none?",            0,   1, BF_NONE,     TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "one?",             0,   1, BF_NONE,     TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "any?",             0, 127, BF_REQUIRED, TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "all?",             0, 127, BF_REQUIRED, TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "deconstruct_keys", 1,   1, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "((void)($b0), $r)", 0, 0, BOPF_SELF },  /* the hash itself */
  { BOP_ANY_HASH, "compact!",         0,   0, BF_ANY,      TY_POLY,        BOPE_HASH_COMPACT_BANG, NULL, 0, 0, BOPF_SELF_OR_NIL },  /* self or nil */
  { BOP_ANY_HASH, "chunk",            0, 127, BF_REQUIRED, TY_ENUMERATOR,  BOPE_NONE },  /* of [key, [[k, v], ...]] pairs */
  { BOP_ANY_HASH, "to_proc",          0, 127, BF_ANY,      TY_PROC,        BOPE_NONE },
  { BOP_ANY_HASH, "first",            0,   0, BF_ANY,      TY_POLY,        BOPE_HASH_FIRST, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },  /* Enumerable's, over the [key, value] pairs */
  { BOP_ANY_HASH, "first",            1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_TAKE },
  { BOP_ANY_HASH, "take",             1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_TAKE },
  { BOP_ANY_HASH, "drop",             1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_DROP },
  { BOP_ANY_HASH, "slice",            0, BOP_ARGC_ANY, BF_ANY, BOPR_SELF, BOPE_HASH_SUBSET, NULL, 0, 0, BOPF_ARGV },  /* a copy, or a key subset */
  { BOP_ANY_HASH, "except",           0, BOP_ARGC_ANY, BF_ANY, BOPR_SELF, BOPE_HASH_SUBSET, NULL, 0, 0, BOPF_ARGV },
  { BOP_ANY_HASH, "dup",              0, 127, BF_ANY,      BOPR_SELF,      BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS },
  { BOP_ANY_HASH, "clone",            0, 127, BF_ANY,      BOPR_SELF,      BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS },
  /* itself's own emission is the universal BOP_ANY_RECV/BSH_RECV path
     ("answers its receiver"), the same as every other kind -- this row
     exists only so the yield-site table (K-033) has a concrete answer to
     find, since it had none for Hash at all before. */
  { BOP_ANY_HASH, "itself",           0, 127, BF_ANY,      BOPR_SELF,      BOPE_NONE },
  { BOP_ANY_HASH, "[]",               0, 127, BF_ANY,      BOPR_HASH_VAL,  BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "delete",           0, 127, BF_ANY,      BOPR_HASH_VAL,  BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "default",          0,   1, BF_ANY,      TY_POLY,        BOPE_HASH_DEFAULT, NULL, 0, 0, BOPF_MAY_NIL },  /* default(key) too (#2409) */
  { BOP_ANY_HASH, "length",           0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { BOP_ANY_HASH, "size",             0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { BOP_ANY_HASH, "count",            0, 127, BF_ANY,      TY_INT,         BOPE_NONE },
  { BOP_ANY_HASH, "<",                1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },  /* subset / superset */
  { BOP_ANY_HASH, "<=",               1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, ">",                1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, ">=",               1,   1, BF_ANY,      TY_BOOL,        BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "keys",             0, 127, BF_ANY,      BOPR_HASH_KEYS, BOPE_NONE },
  { BOP_ANY_HASH, "values",           0, 127, BF_ANY,      BOPR_HASH_VALS, BOPE_NONE, NULL, 0, 0, BOPF_ELEM_NIL },
  { BOP_ANY_HASH, "values_at",        0, BOP_ARGC_ANY, BF_ANY, TY_POLY_ARRAY, BOPE_HASH_VALUES_AT, NULL, 0, 0, BOPF_ARGV },
  { BOP_ANY_HASH, "fetch_values",     0, BOP_ARGC_ANY, BF_ANY, TY_POLY_ARRAY, BOPE_HASH_VALUES_AT, NULL, 0, 0, BOPF_ARGV },
  { BOP_ANY_HASH, "to_a",             0, 127, BF_NONE,     TY_POLY_ARRAY,  BOPE_NONE },
  { BOP_ANY_HASH, "entries",          0, 127, BF_NONE,     TY_POLY_ARRAY,  BOPE_NONE },
  { BOP_ANY_HASH, "sort",             0, 127, BF_NONE,     TY_POLY_ARRAY,  BOPE_NONE },
  { BOP_ANY_HASH, "find",             0, 127, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },  /* the winning [k, v] pair, or nil */
  { BOP_ANY_HASH, "detect",           0, 127, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },
  { BOP_ANY_HASH, "sort_by",          0, 127, BF_REQUIRED, TY_POLY_ARRAY,  BOPE_NONE },  /* pairs ordered by the block value */
  { BOP_ANY_HASH, "sum",              0, 127, BF_REQUIRED, TY_POLY,        BOPE_NONE },  /* boxed accumulation */
  { BOP_ANY_HASH, "sum",              0,   0, BF_NONE,     TY_INT,         BOPE_TEMPLATE, "({ sp_$HHash * _t$t = $r; sp_$HHash_length(_t$t) == 0 ? (sp_int)(0) : (sp_raise_cls(\"TypeError\", \"Array can't be coerced into Integer\"), (sp_int)0); })" },  /* 0 + [k, v] is a TypeError */
  { BOP_ANY_HASH, "select!",          0, 127, BF_REQUIRED, TY_POLY,        BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },  /* self, or nil when nothing was removed */
  { BOP_ANY_HASH, "filter!",          0, 127, BF_REQUIRED, TY_POLY,        BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { BOP_ANY_HASH, "reject!",          0, 127, BF_REQUIRED, TY_POLY,        BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { BOP_ANY_HASH, "keep_if",          0, 127, BF_REQUIRED, BOPR_SELF,      BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "delete_if",        0, 127, BF_REQUIRED, BOPR_SELF,      BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "select",           0, 127, BF_REQUIRED, BOPR_SELF,      BOPE_NONE },
  { BOP_ANY_HASH, "filter",           0, 127, BF_REQUIRED, BOPR_SELF,      BOPE_NONE },
  { BOP_ANY_HASH, "reject",           0, 127, BF_REQUIRED, BOPR_SELF,      BOPE_NONE },
  { BOP_ANY_HASH, "clear",            0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "({ sp_$HHash * _t$t = $r; if (sp_gc_is_frozen(_t$t)) sp_raise_frozen_hash_at(_t$t, $K); sp_$HHash_clear(_t$t); _t$t; })", 0, 0, BOPF_SELF },  /* #2340/#2349/#2351, #3001 */
  { BOP_ANY_HASH, "to_hash",          0,   0, BF_ANY,      BOPR_SELF,      BOPE_TEMPLATE, "$r", 0, 0, BOPF_SELF },  /* the receiver itself, not a copy */
  { BOP_ANY_HASH, "rehash",           0,   0, BF_ANY,      BOPR_SELF,      BOPE_HASH_REHASH, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "compact",          0,   0, BF_ANY,      BOPR_SELF,      BOPE_HASH_COMPACT, NULL, 0, 0, BOPF_COPY_CLASS },
  { BOP_ANY_HASH, "shift",            0,   0, BF_ANY,      TY_POLY,        BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },  /* a [key, value] pair, or nil (#2349) */
  { BOP_ANY_HASH, "has_key?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "key?",             0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "include?",         0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "member?",          0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "has_value?",       0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "value?",           0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "empty?",           0, 127, BF_ANY,      TY_BOOL,        BOPE_NONE },
  { BOP_ANY_HASH, "each_with_object", 1, 127, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE },  /* #2540 */
  { BOP_ANY_HASH, "flatten",          0,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_FLATTEN },
  { BOP_ANY_HASH, "assoc",            1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_ASSOC, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "rassoc",           1,   1, BF_ANY,      TY_POLY_ARRAY,  BOPE_HASH_ASSOC, NULL, 0, 0, BOPF_MAY_NIL },

  /* Hash, any kind: the forms of CRuby's Hash methods (Enumerable's too)
     no row above covers, so that each has a row with its counts, its
     block rule and whether it answers the receiver (BOPF_SELF,
     BOPF_SELF_OR_NIL, bop_answers_self). They type nothing, apart from
     `[]=` and `store`, which state the value they store: inference keeps
     infer_hash_call's rules after the lookup and the ones after it, and
     codegen the legacy chain. Each fits only calls no row above fits.
     to_h without a block answers the receiver only when its class is
     exactly Hash, so it carries no flag. */
  { BOP_ANY_HASH, "[]=",              2,   2, BF_ANY,      BOPR_HASH_STORE, BOPE_NONE },  /* the assigned value */
  { BOP_ANY_HASH, "store",            2,   2, BF_ANY,      BOPR_HASH_STORE, BOPE_NONE },
  { BOP_ANY_HASH, "fetch",            1,   2, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  /* One ordinary key is the same read as []. A path of unknown depth
     (even a single splat) or multiple steps can return any Ruby value. */
  { BOP_ANY_HASH, "dig",              1,   1, BF_ANY,      TY_POLY,        BOPE_HASH_DIG, NULL, 0, 0, BOPF_MAY_NIL | BOPF_SPREAD },
  { BOP_ANY_HASH, "dig",              1,   1, BF_ANY,      BOPR_HASH_VAL,  BOPE_HASH_AREF, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "dig",              2, BOP_ARGC_ANY, BF_ANY, TY_POLY,    BOPE_HASH_DIG, NULL, 0, 0, BOPF_MAY_NIL | BOPF_ARGV },
  { BOP_ANY_HASH, "==",               1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "!=",               1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "eql?",             1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "hash",             0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "default_proc=",    1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },  /* the assigned proc */
  { BOP_ANY_HASH, "compare_by_identity", 0,   0, BF_ANY,      BOPR_SELF,      BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "merge",            1, 127, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "merge!",           0, 127, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "update",           0, 127, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { BOP_ANY_HASH, "transform_keys!",  1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* by a Hash of new keys */
  { BOP_ANY_HASH, "transform_keys!",  0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "transform_values!", 0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "transform_keys!",  0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },  /* blockless: an Enumerator */
  { BOP_ANY_HASH, "transform_values!", 0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "transform_keys",   0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },  /* blockless: an Enumerator */
  { BOP_ANY_HASH, "transform_values", 0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "transform_keys",   0,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "transform_values", 0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "each",             0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* the walks answer the receiver */
  { BOP_ANY_HASH, "each_pair",        0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_key",         0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_value",       0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_with_index",  0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_entry",       0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "reverse_each",     0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_slice",       1,   1, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_cons",        1,   1, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_HASH, "each_entry",       0,   0, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },  /* blockless: an Enumerator */
  { BOP_ANY_HASH, "reverse_each",     0,   0, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "each_slice",       1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "each_cons",        1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "keep_if",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "delete_if",        0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "select!",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "filter!",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "reject!",          0,   0, BF_NONE,     TY_ENUMERATOR,  BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_HASH, "chunk",            0,   0, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "find",             1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "detect",           1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "slice_before",     1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "slice_after",      1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "each_with_object", 1,   1, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },  /* the memo */
  { BOP_ANY_HASH, "to_h",             0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },  /* a new Hash of the block's pairs */
  { BOP_ANY_HASH, "map",              0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "collect",          0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "flat_map",         0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "filter_map",       0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "group_by",         0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "partition",        0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "find_all",         0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "sort",             0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "slice_before",     0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "none?",            0,   1, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "one?",             0,   1, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "collect_concat",   0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "chunk_while",      0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "slice_when",       0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "take_while",       0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "drop_while",       0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "find_index",       0,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "min",              0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },
  { BOP_ANY_HASH, "min",              1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "max",              0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },
  { BOP_ANY_HASH, "max",              1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "minmax",           0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "min_by",           0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },
  { BOP_ANY_HASH, "min_by",           1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "max_by",           0,   0, BF_REQUIRED, TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL | BOPF_PAIR },
  { BOP_ANY_HASH, "max_by",           1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "minmax_by",        0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "inject",           0,   2, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "reduce",           0,   2, BF_ANY,      TY_UNKNOWN,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_HASH, "grep",             1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "grep_v",           1,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "cycle",            0,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "sum",              1,   1, BF_NONE,     TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "tally",            0,   1, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "uniq",             0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "zip",              0, 127, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "lazy",             0,   0, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "chain",            0, 127, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },
  { BOP_ANY_HASH, "to_set",           0, 127, BF_ANY,      TY_UNKNOWN,     BOPE_NONE },

  /* Array, any kind (BOP_ANY_ARRAY): the result kinds read off the name,
     arity and block form, some derived from the receiver's kind. The rules
     that read the operands, the block body, the receiver node or the
     receiver's exact kind stay in infer_array_call (analyze_infer_recv.c). */
  { BOP_ANY_ARRAY, "each",                  0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },  /* blockless: an external Enumerator */
  { BOP_ANY_ARRAY, "reverse_each",          0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "each_entry",            0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "each_with_index",       0, 127, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },  /* checks arity on iteration */
  { BOP_ANY_ARRAY, "each_index",            0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "each_slice",            1,   1, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },  /* a materialized Enumerator */
  { BOP_ANY_ARRAY, "each_cons",             1,   1, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "cycle",                 1,   1, BF_NONE,     TY_ENUMERATOR, BOPE_ARRAY_CYCLE_N },
  { BOP_ANY_ARRAY, "slice_before",          1,   1, BF_NONE,     TY_ENUMERATOR, BOPE_ARRAY_SLICE_GROUPS, 0, 0, 0, 0, 3 },  /* stage 3: emit_blockless_enumerator */
  { BOP_ANY_ARRAY, "slice_after",           1,   1, BF_NONE,     TY_ENUMERATOR, BOPE_ARRAY_SLICE_GROUPS, 0, 0, 0, 0, 3 },
  { BOP_ANY_ARRAY, "each_with_object",      1, 127, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },  /* #2540 */
  { BOP_ANY_ARRAY, "chunk",                 0, 127, BF_REQUIRED, TY_ENUMERATOR, BOPE_NONE },  /* [key, run] pairs */
  { BOP_ANY_ARRAY, "select",                0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "reject",                0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "filter",                0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "find_all",              0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "sort_by",               0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "sort_by!",              0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "find",                  1, 127, BF_REQUIRED, TY_POLY,       BOPE_ARRAY_FIND, NULL, 0, 0, BOPF_MAY_NIL },  /* find(ifnone): the element or the proc's value */
  { BOP_ANY_ARRAY, "detect",                1, 127, BF_REQUIRED, TY_POLY,       BOPE_ARRAY_FIND, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "find",                  0,   0, BF_REQUIRED, BOPR_ELEM,     BOPE_ARRAY_FIND, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "detect",                0,   0, BF_REQUIRED, BOPR_ELEM,     BOPE_ARRAY_FIND, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "bsearch",               0, 127, BF_REQUIRED, BOPR_ELEM,     BOPE_ARRAY_BSEARCH, NULL, 0, 0, BOPF_MAY_NIL },  /* element or nil */
  { BOP_ANY_ARRAY, "bsearch_index",         0, 127, BF_REQUIRED, TY_INT,        BOPE_ARRAY_BSEARCH, NULL, 0, 0, BOPF_MAY_NIL },  /* index, or nil */
  { BOP_ANY_ARRAY, "at",                    1,   1, BF_ANY,      BOPR_ELEM,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },  /* like [i] */
  { BOP_ANY_ARRAY, "length",                0, 127, BF_ANY,      TY_INT,        BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { BOP_ANY_ARRAY, "size",                  0, 127, BF_ANY,      TY_INT,        BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { BOP_ANY_ARRAY, "count",                 0, 127, BF_ANY,      TY_INT,        BOPE_NONE },
  { BOP_ANY_ARRAY, "first",                 1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_int _t$t = $i0; if (_t$t < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\"); sp_$AArray_slice($r, 0, _t$t); })", 0, 0, BOPF_KEEP_ELEMS },  /* first(n)/last(n): a subarray */
  { BOP_ANY_ARRAY, "last",                  1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_int _t$t = $i0; if (_t$t < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\"); sp_$AArray_slice($r, -_t$t, _t$t); })", 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "first",                 0, 127, BF_ANY,      BOPR_ELEM,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "last",                  0, 127, BF_ANY,      BOPR_ELEM,     BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "min",                   1,   1, BF_NONE,     BOPR_SELF,     BOPE_ARRAY_NMIN, NULL, 0, 0, BOPF_KEEP_ELEMS },  /* min(n)/max(n): a subarray */
  { BOP_ANY_ARRAY, "max",                   1,   1, BF_NONE,     BOPR_SELF,     BOPE_ARRAY_NMIN, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "min",                   0, 127, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_EXTREME, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "max",                   0, 127, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_EXTREME, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "pop",                   1,   1, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_SHIFT_N, NULL, 0, 0, BOPF_KEEP_ELEMS },  /* pop(n)/shift(n): the removed subarray */
  { BOP_ANY_ARRAY, "shift",                 1,   1, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_SHIFT_N, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "pop",                   0, 127, BF_ANY,      BOPR_ELEM,     BOPE_NONE, NULL, 0, 0, BOPF_TAKEN_NIL },
  { BOP_ANY_ARRAY, "shift",                 0, 127, BF_ANY,      BOPR_ELEM,     BOPE_NONE, NULL, 0, 0, BOPF_TAKEN_NIL },
  { BOP_ANY_ARRAY, "slice",                 2,   2, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $gsp_int _t$u = $i0; sp_int _t$v = $i1; sp_int _t$w = sp_$AArray_length(_t$t); (_t$v < 0 || _t$u > _t$w || _t$u < -_t$w) ? (sp_$AArray *)0 : sp_$AArray_slice(_t$t, _t$u, _t$v); })", 0, 0, BOPF_MAY_NIL | BOPF_KEEP_ELEMS },  /* nil for a negative length or a start outside [-len, len] */
  { BOP_ANY_ARRAY, "slice!",                2,   2, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $h; sp_int _t$u = $k0; sp_int _t$v = $k1; sp_$AArray_slice_bang(_t$t, _t$u, _t$t && _t$t->frozen ? _t$v : sp_ary_slice_len_chk(_t$u, _t$v, _t$t ? _t$t->len : 0)); })", 0, 0, BOPF_MAY_NIL | BOPF_KEEP_ELEMS },  /* the removed subarray */
  { BOP_ANY_ARRAY, "cycle",                 0, 127, BF_REQUIRED, TY_NIL,        BOPE_NONE },  /* the block form returns nil */
  { BOP_ANY_ARRAY, "minmax",                0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_ELEM_NIL },  /* [min, max], [nil, nil] when empty */
  { BOP_ANY_ARRAY, "join",                  0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { BOP_ANY_ARRAY, "pack",                  1,   1, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_$AArray_pack($h, $s0)", 0, 0, BOPF_KEYWORDS },
  { BOP_ANY_ARRAY, "pack",                  2,   2, BF_ANY,      TY_POLY,       BOPE_ARRAY_PACK_BUFFER, NULL, 0, 0, BOPF_KEYWORDS },
  { TY_POLY, "pack",                       2,   2, BF_ANY,      TY_POLY,       BOPE_ARRAY_PACK_BUFFER, NULL, 0, 0, BOPF_KEYWORDS },
  { BOP_ANY_ARRAY, "inspect",               0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { BOP_ANY_ARRAY, "to_s",                  0, 127, BF_ANY,      TY_STRING,     BOPE_NONE },
  { BOP_ANY_ARRAY, "empty?",                0, 127, BF_ANY,      TY_BOOL,       BOPE_NONE, NULL, 0, 0, BOPF_NO_RAISE },
  { BOP_ANY_ARRAY, "include?",              0, 127, BF_ANY,      TY_BOOL,       BOPE_NONE },
  { BOP_ANY_ARRAY, "frozen?",               0, 127, BF_ANY,      TY_BOOL,       BOPE_NONE },
  { BOP_ANY_ARRAY, "all?",                  0,   1, BF_ANY,      TY_BOOL,       BOPE_NONE },
  { BOP_ANY_ARRAY, "any?",                  0,   1, BF_ANY,      TY_BOOL,       BOPE_NONE },
  { BOP_ANY_ARRAY, "none?",                 0,   1, BF_ANY,      TY_BOOL,       BOPE_NONE },
  { BOP_ANY_ARRAY, "one?",                  0,   1, BF_ANY,      TY_BOOL,       BOPE_NONE },
  { BOP_ANY_ARRAY, "select!",               0, 127, BF_REQUIRED, TY_POLY,       BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },  /* self, or nil when nothing was removed */
  { BOP_ANY_ARRAY, "filter!",               0, 127, BF_REQUIRED, TY_POLY,       BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "reject!",               0, 127, BF_REQUIRED, TY_POLY,       BOPE_NONE, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "flatten!",              1,   1, BF_ANY,      TY_POLY,       BOPE_ARRAY_FLATTEN, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },  /* self or nil */
  { BOP_ANY_ARRAY, "uniq!",                 0,   0, BF_NONE,     TY_POLY,       BOPE_TEMPLATE, "sp_$AArray_uniq_bangq($r)", 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },  /* self, or nil when a no-op */
  { BOP_ANY_ARRAY, "compact!",              0,   0, BF_NONE,     TY_POLY,       BOPE_ARRAY_COMPACT_BANG, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { BOP_ANY_ARRAY, "flatten!",              0,   0, BF_NONE,     TY_POLY,       BOPE_ARRAY_COMPACT_BANG, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "keep_if",               0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },  /* always self */
  { BOP_ANY_ARRAY, "delete_if",             0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "each_index",            0, 127, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_EACH_INDEX, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "reverse",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },  /* flatten: typed arrays have no nesting */
  { BOP_ANY_ARRAY, "sort",                  0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "uniq",                  0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "to_a",                  0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF_EXACT | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "itself",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "to_ary",                0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "deconstruct",           0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "entries",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "dup",                   0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "clone",                 0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "compact",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE },
  { BOP_ANY_ARRAY, "flatten",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "clear",                 0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "transpose",             0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE },
  { BOP_ANY_ARRAY, "shuffle",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "reverse!",              0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "sort!",                 0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "shuffle!",              0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEYWORDS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "rotate!",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "rotate",                0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "insert",                0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "push",                  0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },  /* no values (a block operand is never called): self, or FrozenError */
  { BOP_ANY_ARRAY, "concat",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },  /* no values (a block operand is never called): self, or FrozenError */
  { BOP_ANY_ARRAY, "concat",                0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "freeze",                0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "replace",               0, 127, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "values_at",             1, 127, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_VALUES_AT, NULL, 0, 0, BOPF_ELEM_NIL },
  { BOP_ANY_ARRAY, "union",                 0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_$AArray_uniq($r)", 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "fetch_values",          1, 127, BF_NONE,     BOPR_SELF,     BOPE_ARRAY_FETCH_VALUES, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "fetch_values",          1, 127, BF_REQUIRED, TY_POLY_ARRAY, BOPE_ARRAY_FETCH_VALUES },  /* fallback values mix in (#2368) */
  { BOP_ANY_ARRAY, "zip",                   0, 127, BF_NONE,     TY_POLY_ARRAY, BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "zip",                   0, 127, BF_REQUIRED, TY_NIL,        BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },  /* the block form returns nil */
  { BOP_ANY_ARRAY, "product",               0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_ARRAY_PRODUCT, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },  /* the block form returns self */
  { BOP_ANY_ARRAY, "product",               0, 127, BF_NONE,     TY_POLY_ARRAY, BOPE_ARRAY_PRODUCT, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "combination",           0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* block forms return self */
  { BOP_ANY_ARRAY, "permutation",           0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "repeated_combination",  0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "repeated_permutation",  0, 127, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "each_slice",            1,   1, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* Ruby >= 3.1: the block form returns self */
  { BOP_ANY_ARRAY, "each_cons",             1,   1, BF_REQUIRED, BOPR_SELF,     BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "delete",                1,   1, BF_REQUIRED, TY_POLY,       BOPE_ARRAY_DELETE, NULL, 0, 0, BOPF_TAKEN_NIL },  /* the not-found block's value mixes in */
  { BOP_ANY_ARRAY, "delete",                1,   1, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_DELETE, NULL, 0, 0, BOPF_TAKEN_NIL },
  { BOP_ANY_ARRAY, "delete_at",             1,   1, BF_ANY,      BOPR_ELEM,     BOPE_TEMPLATE, "$<sp_$AArray_delete_at$O($h, $i0)$>", 0, 0, BOPF_TAKEN_NIL },   /* the element, or nil: an sp_oint for the scalar kinds */

  /* Array, any kind: the codegen rows emit_array_call looks up before its
     typed-array and poly-array arms ($A names the variant). A row narrower
     than the inference row of its name answers what that row answers; one
     with no inference row of its own answers what the rules after the
     lookup answered for any Array receiver. take/drop (a lazy receiver
     node), dig(i) (a splat), slice!(x), sum(seed), +, the set operations
     with operands (the operand's kind), push/<</append (a literal
     receiver), assoc/rassoc (a typed receiver falls to the reopen rules)
     and the block forms of uniq!/compact!/flatten! carry none. */
  { BOP_ANY_ARRAY, "length",                0,   0, BF_NONE,     TY_INT,        BOPE_ARRAY_NIL_RECV },
  { BOP_ANY_ARRAY, "size",                  0,   0, BF_NONE,     TY_INT,        BOPE_ARRAY_NIL_RECV },
  { BOP_ANY_ARRAY, "count",                 0,   0, BF_NONE,     TY_INT,        BOPE_ARRAY_NIL_RECV },
  { BOP_ANY_ARRAY, "empty?",                0,   0, BF_ANY,      TY_BOOL,       BOPE_ARRAY_NIL_RECV },
  { BOP_ANY_ARRAY, "first",                 0,   0, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_FIRST, NULL, 0, 0, BOPF_MAY_NIL },  /* an Integer / Float element with its nil */
  { BOP_ANY_ARRAY, "shift",                 0,   0, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_POP_SHIFT, NULL, 0, 0, BOPF_TAKEN_NIL },  /* nil when empty: an sp_oint for the scalar kinds */
  { BOP_ANY_ARRAY, "pop",                   0,   0, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_POP_SHIFT, NULL, 0, 0, BOPF_TAKEN_NIL },
  { BOP_ANY_ARRAY, "sample",                0,   0, BF_ANY,      BOPR_ELEM,     BOPE_TEMPLATE, "$<sp_$AArray_sample$O($r)$>", 0, 0, BOPF_KEYWORDS | BOPF_MAY_NIL },  /* one element, or nil when empty; was TY_UNKNOWN without BOPF_INFERRED, an unfinished row -- no argument, so no ambiguity with sample(n)'s random:-kwarg case below */
  { BOP_ANY_ARRAY, "inspect",               0,   0, BF_ANY,      TY_STRING,     BOPE_TEMPLATE, "sp_$AArray_inspect($r)" },
  { BOP_ANY_ARRAY, "to_a",                  0,   0, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_NIL_RECV, NULL, 0, 0, BOPF_SELF_EXACT | BOPF_KEEP_ELEMS },  /* the receiver; nil.to_a is [] */
  { BOP_ANY_ARRAY, "to_ary",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "$r", 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "entries",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_NIL_RECV, NULL, 0, 0, BOPF_KEEP_ELEMS },  /* a copy; nil has no entries */
  { BOP_ANY_ARRAY, "deconstruct",           0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "$r", 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "dup",                   0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_$AArray_dup($r)", 0, 0, BOPF_COPY_CLASS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "clone",                 0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; sp_$AArray *_t$u = sp_$AArray_dup(_t$t); if (_t$t) _t$u->frozen = _t$t->frozen; _t$u; })", 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS | BOPF_KEEP_ELEMS },  /* the frozen flag carries over; nil.clone is nil */
  { BOP_ANY_ARRAY, "clone",                 1,   1, BF_ANY,      BOPR_SELF,     BOPE_COPY_CLONE, NULL, 0, 0, BOPF_COPY_CLASS | BOPF_KEYWORDS | BOPF_KEEP_ELEMS },  /* freeze: forces the flag, or (nil) carries it over */
  { BOP_ANY_ARRAY, "compact",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_$AArray_compact($r)" },  /* drops the nil elements */
  { BOP_ANY_ARRAY, "shuffle",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_$AArray_shuffle($r)", 0, 0, BOPF_KEYWORDS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "reverse",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = sp_$AArray_dup($r); sp_$AArray_reverse_bang(_t$t); _t$t; })", 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "clear",                 0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); if (_t$t) _t$t->len = 0; _t$t; })", 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "values_at",             0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "((void)($r), sp_$AArray_new())" },  /* no indices: empty (#2980) */
  { BOP_ANY_ARRAY, "intersection",          0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_$AArray_dup($r)", 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },  /* a fold over nothing: a copy (#3851) */
  { BOP_ANY_ARRAY, "difference",            0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_$AArray_dup($r)", 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "insert",                1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; SP_GC_ROOT(_t$t); (void)($k0); if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF },  /* no values: self, or FrozenError */
  { BOP_ANY_ARRAY, "take",                  1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; SP_GC_ROOT(_t$t); sp_int _t$u = $i0; if (_t$u < 0) sp_raise_cls(\"ArgumentError\", \"attempt to take negative size\"); sp_$AArray_slice(_t$t, 0, _t$u); })", 0, 0, BOPF_KEEP_ELEMS },  /* was TY_UNKNOWN without BOPF_INFERRED, an unfinished row -- the answer never depended on anything but the receiver's own kind */
  { BOP_ANY_ARRAY, "drop",                  1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; SP_GC_ROOT(_t$t); sp_int _t$u = $i0; if (_t$u < 0) sp_raise_cls(\"ArgumentError\", \"attempt to drop negative size\"); sp_$AArray_slice(_t$t, _t$u, _t$t->len - _t$u); })", 0, 0, BOPF_KEEP_ELEMS },  /* same as take above */
  { BOP_ANY_ARRAY, "last",                  0,   0, BF_ANY,      BOPR_ELEM,     BOPE_ARRAY_LAST, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "join",                  0,   1, BF_ANY,      TY_STRING,     BOPE_ARRAY_JOIN },
  { BOP_ANY_ARRAY, "[]",                    2,   2, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $gsp_int _t$u = $i0; sp_int _t$v = $i1; sp_int _t$w = sp_$AArray_length(_t$t); (_t$v < 0 || _t$u > _t$w || _t$u < -_t$w) ? (sp_$AArray *)0 : sp_$AArray_slice(_t$t, _t$u, _t$v); })", 0, 0, BOPF_MAY_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "dig",                   1,   1, BF_ANY,      BOPR_ELEM,     BOPE_TEMPLATE, "$<sp_$AArray_get$O($h, $i0)$>", 0, 0, BOPF_MAY_NIL },  /* one step: arr[i]; an Integer or Float element with its nil (sp_IntArray_get_o) */
  { BOP_ANY_ARRAY, "slice!",                1,   1, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_SLICE_BANG_RANGE, NULL, BOP_K(TY_RANGE) | BOP_K(TY_FLOAT_RANGE), 0, BOPF_MAY_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "slice!",                1,   1, BF_ANY,      BOPR_ELEM,     BOPE_TEMPLATE, "$<({ sp_$AArray *_t$t = $h; sp_int _t$u = $k0; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); sp_$AArray_delete_at$O(_t$t, _t$u); })$>", BOP_K(TY_INT), 0, BOPF_TAKEN_NIL },  /* an Integer index: the element, or nil; a frozen Array raises before the index is looked at (delete_at answers nil out of range) */
  { BOP_ANY_ARRAY, "slice!",                1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_TEMPLATE, "$<({ sp_$AArray *_t$t = $h; sp_int _t$u = $k0; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); sp_$AArray_delete_at$O(_t$t, _t$u); })$>", 0, 0, BOPF_MAY_NIL | BOPF_INFERRED },  /* another index: a boxed one may be a Range, the rule after the lookup answers */
  { BOP_ANY_ARRAY, "uniq!",                 0,   0, BF_REQUIRED, TY_POLY,       BOPE_TEMPLATE, "sp_$AArray_uniq_bangq($r)", 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "reverse!",              0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; sp_$AArray_reverse_bang(_t$t); _t$t; })", 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "shuffle!",              0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; sp_$AArray_shuffle_bang(_t$t); _t$t; })", 0, 0, BOPF_SELF | BOPF_KEYWORDS | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "sort!",                 0,   0, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_SORT_BANG, NULL, 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "rotate!",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $gsp_$AArray_rotate_bang(_t$t, 1); _t$t; })", 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "rotate!",               1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $gsp_$AArray_rotate_bang(_t$t, $i0); _t$t; })", 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "rotate",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = sp_$AArray_dup($r); SP_GC_ROOT(_t$t); sp_$AArray_rotate_bang(_t$t, 1); _t$t; })", 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "rotate",                1,   1, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = sp_$AArray_dup($r); SP_GC_ROOT(_t$t); sp_$AArray_rotate_bang(_t$t, $i0); _t$t; })", 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "minmax",                0,   0, BF_NONE,     BOPR_SELF,     BOPE_ARRAY_MINMAX, NULL, 0, 0, BOPF_ELEM_NIL },
  { BOP_ANY_ARRAY, "sort",                  0,   0, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_SORT, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "uniq",                  0,   0, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_UNIQ, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "replace",               1,   1, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_REPLACE, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  /* + & | - and the named set operations state their result by the operands'
     kinds (bop_result_args): the named forms fold it over every operand. */
  { BOP_ANY_ARRAY, "+",                     1,   1, BF_ANY,      BOPR_ARRAY_PLUS,  BOPE_ARRAY_PLUS, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "&",                     1,   1, BF_ANY,      BOPR_ARRAY_SETOP, BOPE_ARRAY_SETOP, NULL, 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "|",                     1,   1, BF_ANY,      BOPR_ARRAY_SETOP, BOPE_ARRAY_SETOP, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "-",                     1,   1, BF_ANY,      BOPR_ARRAY_SETOP, BOPE_ARRAY_SETOP, NULL, 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "intersection",          1, 127, BF_ANY,      BOPR_ARRAY_SETOP, BOPE_ARRAY_SETOP, NULL, 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "union",                 1, 127, BF_ANY,      BOPR_ARRAY_SETOP, BOPE_ARRAY_SETOP, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "difference",            1, 127, BF_ANY,      BOPR_ARRAY_SETOP, BOPE_ARRAY_SETOP, NULL, 0, 0, BOPF_ARGS_BUILTIN | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "intersect?",            1,   1, BF_ANY,      TY_BOOL,       BOPE_ARRAY_INTERSECT_P, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "sum",                   0,   0, BF_NONE,     BOPR_ARRAY_SUM, BOPE_ARRAY_SUM0 },
  { BOP_ANY_ARRAY, "compact!",              0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_ARRAY_COMPACT_BANG, NULL, 0, 0, BOPF_SELF_OR_NIL },
  { BOP_ANY_ARRAY, "flatten!",              0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_ARRAY_COMPACT_BANG, NULL, 0, 0, BOPF_SELF_OR_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "flatten",               0,   1, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_FLATTEN, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "push",                  1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "<<",                    1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "append",                1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "insert",                2, 127, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_INSERT_N, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "transpose",             0,   0, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_TRANSPOSE },
  { BOP_ANY_ARRAY, "assoc",                 1,   1, BF_ANY,      BOPR_ASSOC,    BOPE_ARRAY_ASSOC, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "rassoc",                1,   1, BF_ANY,      BOPR_ASSOC,    BOPE_ARRAY_ASSOC, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "combination",           1,   1, BF_NONE,     BOPR_ARRAY_TUPLES, BOPE_ARRAY_COMBINATION },
  { BOP_ANY_ARRAY, "repeated_combination",  1,   1, BF_NONE,     BOPR_ARRAY_TUPLES, BOPE_ARRAY_COMBINATION },
  { BOP_ANY_ARRAY, "repeated_permutation",  1,   1, BF_NONE,     BOPR_ARRAY_TUPLES, BOPE_ARRAY_COMBINATION },
  { BOP_ANY_ARRAY, "permutation",           0,   1, BF_NONE,     BOPR_ARRAY_TUPLES, BOPE_ARRAY_COMBINATION },
  { BOP_ANY_ARRAY, "permutation",           2, 127, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },  /* too many: an Enumerator that raises when walked */
  { BOP_ANY_ARRAY, "fetch_values",          0,   0, BF_NONE,     BOPR_SELF,     BOPE_ARRAY_FETCH_VALUES0, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "fetch_values",          0,   0, BF_REQUIRED, TY_POLY_ARRAY, BOPE_ARRAY_FETCH_VALUES0 },
  { BOP_ANY_ARRAY, "all?",                  0,   0, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED0 },
  { BOP_ANY_ARRAY, "any?",                  0,   0, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED0 },
  { BOP_ANY_ARRAY, "none?",                 0,   0, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED0 },
  { BOP_ANY_ARRAY, "one?",                  0,   0, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED0 },
  { BOP_ANY_ARRAY, "dig",                   2, 127, BF_ANY,      TY_POLY,       BOPE_ARRAY_DIG_N, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "sum",                   1,   1, BF_NONE,     BOPR_ARRAY_SUM_SEED, BOPE_ARRAY_SUM1, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "concat",                1, 127, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_CONCAT, NULL, 0, 0, BOPF_SELF | BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "index",                 1,   1, BF_ANY,      BOPR_ARRAY_INDEX, BOPE_ARRAY_INDEX_V, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "find_index",            1,   1, BF_ANY,      BOPR_ARRAY_INDEX, BOPE_ARRAY_INDEX_V, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "rindex",                1,   1, BF_ANY,      BOPR_ARRAY_INDEX, BOPE_ARRAY_INDEX_V, NULL, 0, 0, BOPF_MAY_NIL },

  /* Array, any kind: the forms of CRuby's Array methods no row above
     covers, so that each has a row with its counts, its block rule and
     whether it answers the receiver (BOPF_SELF, BOPF_SELF_OR_NIL,
     bop_answers_self). Most type nothing, but the blockless Enumerable
     calls (BOPF_NOT_CHAIN_RECV): inference keeps the rules after the
     lookup, which read the operands, the block or the call's place, and
     codegen the legacy chain. Each fits only calls no row above fits.
     An index or count whose kind says the answer (an Integer, a Range)
     states it in rows that guard it; the unguarded row of the name stays
     for every other kind of index, which the rules read. */
  { BOP_ANY_ARRAY, "[]",                    1,   1, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, BOP_K(TY_RANGE) | BOP_K(TY_FLOAT_RANGE) | BOP_K(TY_ENUMERATOR), 0, BOPF_MAY_NIL | BOPF_KEEP_ELEMS },  /* a subarray */
  { BOP_ANY_ARRAY, "[]",                    1,   1, BF_ANY,      BOPR_ELEM,     BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_MAY_NIL },  /* an element */
  { BOP_ANY_ARRAY, "[]",                    1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },  /* an element, or a subarray for a Range */
  /* slice: the blockless call only; a block the builtin leaves unused is
     read by the rule after the lookup, and a block that runs code is not
     this call */
  { BOP_ANY_ARRAY, "slice",                 1,   1, BF_NONE,     BOPR_SELF,     BOPE_NONE, NULL, BOP_K(TY_RANGE) | BOP_K(TY_FLOAT_RANGE) | BOP_K(TY_ENUMERATOR), 0, BOPF_MAY_NIL | BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "slice",                 1,   1, BF_NONE,     BOPR_ELEM,     BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "slice",                 1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "[]=",                   2,   3, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },  /* the assigned value */
  { BOP_ANY_ARRAY, "fetch",                 1,   1, BF_NONE,     BOPR_ELEM,     BOPE_NONE },  /* split off the blockless, 1-arg (KeyError-on-miss) case: always the element kind. BF_NONE, not BF_ANY: a block form (fetch(i) { ... }) answers the block's own tail type compared against the element kind, a separate hand-written rule this row must not shadow. */
  { BOP_ANY_ARRAY, "fetch",                 1,   1, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "fetch",                 2,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },  /* the 2-arg (with-default) case stays deferred: the default's own type can disagree with the element kind */
  { BOP_ANY_ARRAY, "==",                    1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  /* != negates ==: without ARGS_BUILTIN a typed Array subclass argument
     was constant-folded as a non-Array object (plain_array != page → true). */
  { BOP_ANY_ARRAY, "!=",                    1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "eql?",                  1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "<=>",                   1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ARGS_BUILTIN },
  { BOP_ANY_ARRAY, "hash",                  0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "member?",               1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "sample",                1,   1, BF_ANY,      BOPR_SELF,     BOPE_NONE, NULL, BOP_K(TY_INT), 0, BOPF_KEYWORDS | BOPF_KEEP_ELEMS },  /* sample(n): n elements; sample(random: r) is told by its syntax, not its kind */
  { BOP_ANY_ARRAY, "sample",                0,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEYWORDS | BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "push",                  0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF },  /* no values (a block operand is never called): self, or FrozenError */
  { BOP_ANY_ARRAY, "push",                  0, 127, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "append",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF },  /* no values (a block operand is never called): self, or FrozenError */
  { BOP_ANY_ARRAY, "append",                0, 127, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "unshift",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF },  /* no values (a block operand is never called): self, or FrozenError */
  { BOP_ANY_ARRAY, "unshift",               1, 127, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_PREPEND, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "prepend",               0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t && _t$t->frozen) sp_raise_frozen_array_at(_t$t, $Y); _t$t; })", 0, 0, BOPF_SELF },  /* no values: self, or FrozenError (K-035, mirrors insert's identical argc-0 row) */
  { BOP_ANY_ARRAY, "prepend",               1, 127, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_PREPEND, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "fill",                  0,   3, BF_ANY,      BOPR_SELF,     BOPE_ARRAY_FILL, NULL, 0, 0, BOPF_SELF },  /* fill(v, ...) or fill(...) { } */
  { BOP_ANY_ARRAY, "map!",                  0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "collect!",              0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "map!",                  0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },  /* blockless: an Enumerator */
  { BOP_ANY_ARRAY, "collect!",              0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "map",                   0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "map",                   0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "collect",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "collect",               0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "each",                  0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },  /* the walks answer the receiver */
  { BOP_ANY_ARRAY, "reverse_each",          0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "each_with_index",       0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "each_entry",            0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_SELF },
  { BOP_ANY_ARRAY, "each_with_object",      1,   1, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE },  /* the memo */
  { BOP_ANY_ARRAY, "keep_if",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },  /* blockless: an Enumerator */
  { BOP_ANY_ARRAY, "delete_if",             0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "select",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "filter",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "reject",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "find_all",              0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "sort_by",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "sort_by!",              0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "select!",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "filter!",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "reject!",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "bsearch",               0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_ARRAY_BSEARCH },
  { BOP_ANY_ARRAY, "bsearch_index",         0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "chunk",                 0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "find",                  0,   1, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "detect",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "detect",                1,   1, BF_NONE,     TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "rfind",                 0,   1, BF_NONE,     TY_UNKNOWN,    BOPE_NONE },
  /* (a count that raises ArgumentError: typed, for the slot the call stands in) */
  { BOP_ANY_ARRAY, "find",                  2, 127, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "detect",                2, 127, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "rfind",                 2, 127, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "rfind",                 0,   1, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "index",                 0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "index",                 0,   0, BF_REQUIRED, TY_INT,        BOPE_ARRAY_BLOCK_INDEX, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "find_index",            0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "find_index",            0,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "rindex",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE },
  { BOP_ANY_ARRAY, "rindex",                0,   0, BF_REQUIRED, TY_INT,        BOPE_ARRAY_BLOCK_INDEX, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "slice_before",          0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "slice_when",            0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "chunk_while",           0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "chunk_while",           0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "flat_map",              0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "flat_map",              0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "collect_concat",        0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "collect_concat",        0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "filter_map",            0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "filter_map",            0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "group_by",              0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "group_by",              0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "partition",             0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "partition",             0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "minmax_by",             0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "minmax_by",             0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_ELEM_NIL },
  { BOP_ANY_ARRAY, "take_while",            0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "take_while",            0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "drop_while",            0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "drop_while",            0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "min_by",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "min_by",                0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "min_by",                1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "max_by",                0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_NONE, NULL, 0, 0, BOPF_NOT_CHAIN_RECV },
  { BOP_ANY_ARRAY, "max_by",                0,   0, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "max_by",                1,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "grep",                  1,   1, BF_NONE,     TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "grep",                  1,   1, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "grep_v",                1,   1, BF_NONE,     TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_KEEP_ELEMS },
  { BOP_ANY_ARRAY, "grep_v",                1,   1, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "inject",                0,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "reduce",                0,   2, BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "sum",                   0,   1, BF_REQUIRED, TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL },
  { BOP_ANY_ARRAY, "tally",                 0,   1, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "to_h",                  0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "lazy",                  0,   0, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "chain",                 0, 127, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },
  { BOP_ANY_ARRAY, "to_set",                0, 127, BF_ANY,      TY_UNKNOWN,    BOPE_NONE },

  /* Array, any kind: emit_call_body's Array arms that run long before
     emit_array_call, each a row of its own stage looked up where its arm sat
     (codegen_call_array.c). cycle with no count answers an Enumerator, as
     the blockless rows below do, unless the call is a chain's receiver
     (BOPF_NOT_CHAIN_RECV). The
     guarded rows are not read by inference, which answers *(String) and the
     predicates with a Class from its own rules. */
  { BOP_ANY_ARRAY, "cycle",                 0,   0, BF_NONE,     TY_ENUMERATOR, BOPE_ARRAY_CYCLE_ENDLESS, 0, 0, 0, BOPF_NOT_CHAIN_RECV, 3 },  /* stage 3: emit_blockless_enumerator */
  { BOP_ANY_ARRAY, "*",                     1,   1, BF_ANY,      TY_STRING,     BOPE_ARRAY_JOIN_STR, 0, BOP_K(TY_STRING), 0, 0, 4 },  /* stage 4: a join */
  { BOP_ANY_ARRAY, "any?",                  1,   1, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED_CLASS, 0, BOP_K(TY_CLASS), 0, 0, 5 },  /* stage 5: Class === element */
  { BOP_ANY_ARRAY, "all?",                  1,   1, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED_CLASS, 0, BOP_K(TY_CLASS), 0, 0, 5 },
  { BOP_ANY_ARRAY, "none?",                 1,   1, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED_CLASS, 0, BOP_K(TY_CLASS), 0, 0, 5 },
  { BOP_ANY_ARRAY, "one?",                  1,   1, BF_NONE,     TY_BOOL,       BOPE_ARRAY_PRED_CLASS, 0, BOP_K(TY_CLASS), 0, 0, 5 },
  /* Array and Hash, any kind: freeze, frozen? and a Hash's to_h, rows of
     stage 1 looked up in emit_call_freeze_dup_arms, ahead of the families'
     own arms, where the Ranges' rows of the same names are. An Array keeps
     its frozen flag in the struct, a Hash in its GC header. */
  { BOP_ANY_ARRAY, "freeze",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "({ sp_$AArray *_t$t = $r; if (_t$t) _t$t->frozen = 1; _t$t; })", 0, 0, BOPF_SELF | BOPF_KEEP_ELEMS, 1 },
  /* (nil answers frozen? too, true: a typed slot that holds nil is NULL,
     and no nil guard comes ahead of a method nil has) */
  { BOP_ANY_ARRAY, "frozen?",               0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "({ __typeof__($r) _t$t = ($r); !_t$t || _t$t->frozen != 0; })", 0, 0, 0, 1 },
  { BOP_ANY_HASH,  "freeze",                0,   0, BF_ANY,      BOPR_SELF,     BOPE_TEMPLATE, "sp_gc_freeze($r)", 0, 0, BOPF_SELF, 1 },
  { BOP_ANY_HASH,  "frozen?",               0,   0, BF_ANY,      TY_BOOL,       BOPE_TEMPLATE, "sp_gc_is_frozen($r)", 0, 0, 0, 1 },
  { BOP_ANY_HASH,  "to_h",                  0,   0, BF_NONE,     BOPR_SELF,     BOPE_TEMPLATE, "$r", 0, 0, BOPF_SELF_EXACT, 1 },  /* identity */
  /* The reflection lookup alone asks this family, after earlier overrides.
     A set answers the value it was given (BOPR_ARG1). */
  { BOP_IVAR_LESS, "instance_variable_get",      1, 1, BF_NONE, TY_NIL,        BOPE_IVAR_REFLECTION, "get" },
  { BOP_IVAR_LESS, "instance_variable_defined?", 1, 1, BF_NONE, TY_BOOL,       BOPE_IVAR_REFLECTION, "defined" },
  { BOP_IVAR_LESS, "instance_variables",         0, 0, BF_NONE, TY_POLY_ARRAY, BOPE_IVAR_REFLECTION, "list" },
  { BOP_IVAR_LESS, "instance_variable_set",      2, 2, BF_NONE, BOPR_ARG1,     BOPE_IVAR_REFLECTION, "set" },
  { BOP_IVAR_LESS, "remove_instance_variable",   1, 1, BF_NONE, TY_POLY,       BOPE_IVAR_REFLECTION, "remove" },
  /* an ivar of a builtin class's self (desugar_builtin_ivars), on any receiver
     kind: the runtime's map (sp_bivar_*) */
  { BOP_IVAR_LESS, "__bivar_get",                1, 1, BF_NONE, TY_POLY,       BOPE_IVAR_REFLECTION, "bg" },
  { BOP_IVAR_LESS, "__bivar_set",                2, 2, BF_NONE, TY_POLY,       BOPE_IVAR_REFLECTION, "bs" },
  { BOP_IVAR_LESS, "__bivar_defined",            1, 1, BF_NONE, TY_BOOL,       BOPE_IVAR_REFLECTION, "bd" },

};
#define BOP_NROWS ((int)(sizeof bop_rows / sizeof bop_rows[0]))

#undef BZ_IO
#undef BZ_STR
#undef BZ_EMIT_DIRECT
#undef BZ_EMIT_CLOSE
#undef BZ_EMIT_SELF
#undef BZ_EMIT_NONE
#undef BZ_ARG_DIRECT
#undef BZ_ARG_CLOSE
#undef BZ_ARG_SELF
#undef BZ_ARG_NONE

/* Row indices sorted by (receiver kind, name), an O(1) hash table from
   (receiver kind, name) to the first matching position in bop_index[], and an
   O(1) name-only index chaining each name's rows in bop_rows[] table order. */
static int bop_index[BOP_NROWS];
static int *bop_ht;
static unsigned bop_ht_mask;
static int *bop_name_head;
static unsigned bop_name_mask;
static int bop_name_next[BOP_NROWS];
static int bop_indexed;
static int bop_key_first(TyKind rt, const char *name);

static int bop_cmp_key(TyKind rt, const char *name, const BuiltinOp *r) {
#ifdef SP_WORK_COUNT
  g_nt_work++;   /* a probe is a name compare, as sp_streq counts one */
#endif
  if (rt != r->recv) return rt < r->recv ? -1 : 1;
  return strcmp(name, r->name);
}

/* within a name: narrowest arity first, then by argc_min, then as written */
static int bop_sort_cmp(const void *a, const void *b) {
  int i = *(const int *)a, j = *(const int *)b;
  const BuiltinOp *x = &bop_rows[i], *y = &bop_rows[j];
  int r = bop_cmp_key(x->recv, x->name, y);
  if (r) return r;
  int wx = x->argc_max - x->argc_min, wy = y->argc_max - y->argc_min;
  if (wx != wy) return wx - wy;
  if (x->argc_min != y->argc_min) return x->argc_min - y->argc_min;
  return i - j;
}

int bop_is_plain_template(const BuiltinOp *row, BopPlainTmpl *out) {
  if (!row || row->emit != BOPE_TEMPLATE || !row->arg) return 0;
  int uses_r = 0, uses_S = 0, uses_arr = 0, uses_hash = 0, nargs = 0;
  char ak[2] = { 0, 0 };
  for (const char *p = row->arg; *p; p++) {
    if (*p != '$') continue;
    char c1 = p[1];
    if (c1 == 'r') { uses_r++; p++; }
    else if (c1 == 'S') {
      if (nargs > 0 || row->recv != TY_STRING) return 0;
      uses_S++; p++;
    }
    else if (c1 == 'A') {
      if (row->recv != BOP_ANY_ARRAY && !ty_is_array(row->recv)) return 0;
      uses_arr = 1; p++;
    }
    else if (c1 == 'H') {
      if (row->recv != BOP_ANY_HASH && !ty_is_hash(row->recv)) return 0;
      uses_hash = 1; p++;
    }
    else if ((c1 == 'i' || c1 == 's' || c1 == 'f' || c1 == 'b') &&
             (p[2] == '0' || p[2] == '1')) {
      int idx = p[2] - '0';
      if ((uses_r == 0 && uses_S == 0) || idx != nargs) return 0;
      ak[nargs++] = c1;
      p += 2;
    }
    else {
      return 0;
    }
  }
  if ((uses_r == 0) == (uses_S == 0)) return 0;
  if (uses_S > 1 || nargs > row->argc_max) return 0;
  if (out) {
    out->uses_handle = (unsigned char)(uses_S > 0);
    out->uses_arr = (unsigned char)uses_arr;
    out->uses_hash = (unsigned char)uses_hash;
    out->nargs = (unsigned char)nargs;
    out->arg_kind[0] = ak[0];
    out->arg_kind[1] = ak[1];
  }
  return 1;
}

int bop_is_zero_template(const BuiltinOp *row, int *uses_handle_out) {
  BopPlainTmpl pt;
  if (!row || row->argc_min != 0 || !bop_is_plain_template(row, &pt) ||
      pt.nargs != 0 || pt.uses_arr || pt.uses_hash)
    return 0;
  if (uses_handle_out) *uses_handle_out = pt.uses_handle;
  return 1;
}

#ifndef NDEBUG
/* Two emitting rows of one name in different stages must never both fit a
   call: each would emit it at its own place in the chain, and which one ran
   would depend on which lookup the call reached first. They are kept apart
   by arity, by block form, or by an argument guard. */
static int bop_kinds_meet(BopKinds a, BopKinds b) { return !a || !b || (a & b); }
static void bop_check_stages(void) {
  for (int i = 0; i < BOP_NROWS; i++) {
    const BuiltinOp *x = &bop_rows[bop_index[i]];
    for (int j = i + 1; j < BOP_NROWS; j++) {
      const BuiltinOp *y = &bop_rows[bop_index[j]];
      if (bop_cmp_key(x->recv, x->name, y) != 0) break;
      if (x->stage == y->stage || x->emit == BOPE_NONE || y->emit == BOPE_NONE) continue;
      int argc_meet = x->argc_min <= y->argc_max && y->argc_min <= x->argc_max;
      int block_meet = !((x->block == BF_NONE && y->block == BF_REQUIRED) ||
                         (x->block == BF_REQUIRED && y->block == BF_NONE));
      assert(!(argc_meet && block_meet && bop_kinds_meet(x->arg0, y->arg0) &&
               bop_kinds_meet(x->arg1, y->arg1)));
      (void)argc_meet; (void)block_meet;
    }
  }
}

/* Verify every BOPE_TEMPLATE row has non-NULL text, uses only placeholders
   implemented by emit_op_template(), never mixes $r and $S, and restricts $S
   to TY_STRING rows. */
static void bop_check_templates(void) {
  for (int i = 0; i < BOP_NROWS; i++) {
    const BuiltinOp *r = &bop_rows[i];
    if (r->emit != BOPE_TEMPLATE) continue;
    assert(r->arg != NULL);
    int uses_r = 0, uses_S = 0;
    for (const char *p = r->arg; *p; p++) {
      if (*p != '$') continue;
      char c1 = p[1];
      assert(c1 != '\0');
      if (c1 == 'r') { uses_r++; p++; }
      else if (c1 == 'S') { uses_S++; p++; }
      else if (strchr("NhgCHAYO<>[]KTRtuvwxyz", c1)) { p++; }
      else if (strchr("ebfFikcoqsj", c1) && p[2] >= '0' && p[2] <= '9') { p += 2; }
      else { assert(!"unknown BOPE_TEMPLATE placeholder"); }
    }
    assert(!(uses_r && uses_S));
    assert(!uses_S || r->recv == TY_STRING);
    (void)uses_r; (void)uses_S;
  }
}
#endif

static void bop_build_index(void) {
  for (int i = 0; i < BOP_NROWS; i++) bop_index[i] = i;
  qsort(bop_index, BOP_NROWS, sizeof bop_index[0], bop_sort_cmp);
#ifndef NDEBUG
  bop_check_stages();
  bop_check_templates();
#endif
  size_t cap = 16;
  while (cap < (size_t)BOP_NROWS * 4) cap <<= 1;
  bop_ht = sp_xmalloc(cap * sizeof(int));
  if (bop_ht) {
    memset(bop_ht, -1, cap * sizeof(int));
    bop_ht_mask = (unsigned)(cap - 1);
    for (int i = 0; i < BOP_NROWS; i++) {
      const BuiltinOp *r = &bop_rows[bop_index[i]];
      if (i > 0) {
        const BuiltinOp *prev = &bop_rows[bop_index[i - 1]];
        if (prev->recv == r->recv && strcmp(prev->name, r->name) == 0) continue;
      }
      unsigned h = (((unsigned)r->recv * 2654435761u) ^ sp_strhash(r->name)) & bop_ht_mask;
      while (bop_ht[h] >= 0) h = (h + 1) & bop_ht_mask;
      bop_ht[h] = i;
    }
  }
  size_t ncap = 16;
  while (ncap < (size_t)BOP_NROWS * 2) ncap <<= 1;
  bop_name_head = sp_xmalloc(ncap * sizeof(int));
  if (bop_name_head) {
    memset(bop_name_head, -1, ncap * sizeof(int));
    bop_name_mask = (unsigned)(ncap - 1);
    for (int i = BOP_NROWS - 1; i >= 0; i--) {
      const char *nm = bop_rows[i].name;
      unsigned h = sp_strhash(nm) & bop_name_mask;
      while (bop_name_head[h] >= 0 && strcmp(bop_rows[bop_name_head[h]].name, nm) != 0)
        h = (h + 1) & bop_name_mask;
      bop_name_next[i] = bop_name_head[h];
      bop_name_head[h] = i;
    }
  }
  bop_indexed = 1;
}

static int bop_name_first(const char *name) {
  if (!bop_indexed) bop_build_index();
  if (!bop_name_head) return -1;
  unsigned h = sp_strhash(name) & bop_name_mask;
  for (int i; (i = bop_name_head[h]) >= 0; h = (h + 1) & bop_name_mask)
    if (sp_streq(bop_rows[i].name, name)) return i;
  return -1;
}

static int bop_row_fits(const BuiltinOp *r, int argc, int has_block) {
  if (argc < r->argc_min || (argc > r->argc_max && !(r->flags & BOPF_ARGV))) return 0;
  if (r->block == BF_NONE && has_block) return 0;
  if (r->block == BF_REQUIRED && !has_block) return 0;
  return !r->feature || sp_feature_enabled(r->feature);
}

int bop_io_library_row(const BuiltinOp *op) {
  return op && op->recv == TY_IO && op->feature && op->emit != BOPE_NONE;
}

/* A builtin class's own methods (bop_class_find), one table: IO's (#2815).
   pipe, for_fd and new build instances of IO itself (BOPF_OWN_CLASS); pipe's
   block form is a library method's (LR_PIPE_BLOCK's row), so its row takes none;
   select, copy_stream and sysopen answer the same for any IO class. As the
   instance rows do, an emitting row comes first and a typing row after it
   types every count, the counts CRuby rejects too (the arity check raises
   before the call answers). IO.new's answer is the constructor rule's
   (infer_new_call), as every builtin class's new is: its row emits the
   call (BOPF_INFERRED). */
static const BuiltinClassOp bop_class_rows[] = {
  { "IO", { TY_CLASS, "pipe",        0,   0, BF_NONE, TY_POLY_ARRAY, BOPE_TEMPLATE, "sp_io_pipe()", 0, 0, BOPF_OWN_CLASS | BOPF_KEYWORDS } },
  { "IO", { TY_CLASS, "pipe",        0, 127, BF_ANY, TY_POLY_ARRAY, BOPE_NONE, NULL, 0, 0, BOPF_OWN_CLASS | BOPF_KEYWORDS } },
  { "IO", { TY_CLASS, "for_fd",      1,   3, BF_ANY, TY_IO,         BOPE_IO_FOR_FD, NULL, 0, 0, BOPF_OWN_CLASS | BOPF_KEYWORDS } },
  { "IO", { TY_CLASS, "new",         1,   3, BF_ANY, TY_UNKNOWN,    BOPE_IO_FOR_FD, NULL, 0, 0, BOPF_OWN_CLASS | BOPF_KEYWORDS | BOPF_INFERRED } },
  { "IO", { TY_CLASS, "select",      1,   4, BF_ANY, TY_POLY,       BOPE_IO_SELECT } },
  { "IO", { TY_CLASS, "select",      1, 127, BF_ANY, TY_POLY,       BOPE_NONE } },
  { "IO", { TY_CLASS, "copy_stream", 2,   4, BF_ANY, TY_INT,        BOPE_IO_COPY_STREAM } },
  { "IO", { TY_CLASS, "copy_stream", 0, 127, BF_ANY, TY_INT,        BOPE_NONE } },
  { "IO", { TY_CLASS, "sysopen",     1,   3, BF_ANY, TY_INT,        BOPE_IO_SYSOPEN } },
  { "IO", { TY_CLASS, "sysopen",     0, 127, BF_ANY, TY_INT,        BOPE_NONE } },
  /* io/console's: the controlling terminal, or nil where there is none */
  { "IO", { TY_CLASS, "console",     0,   0, BF_NONE, TY_IO,        BOPE_TEMPLATE, "sp_io_console()", 0, 0, BOPF_MAY_NIL, 0, "io/console" } },
  { "IO", { TY_CLASS, "console",     0, 127, BF_ANY, TY_IO,         BOPE_NONE, NULL, 0, 0, BOPF_MAY_NIL, 0, "io/console" } },
  /* a Class.new or Module.new evaluated more than once, the desugar's
     lowering left with no argument and no block (cplan_class_new) */
  { "Class",  { TY_CLASS, "new", 0, 0, BF_NONE, TY_CLASS, BOPE_CLASS_NEW, NULL, 0, 0, BOPF_OWN_CLASS } },
  { "Module", { TY_CLASS, "new", 0, 0, BF_NONE, TY_CLASS, BOPE_CLASS_NEW, NULL, 0, 0, BOPF_OWN_CLASS } },
};

#define BOP_NCLASS ((int)(sizeof bop_class_rows / sizeof bop_class_rows[0]))
enum { BOP_CLASS_BUCKETS = 32 };
static int bop_class_head[BOP_CLASS_BUCKETS], bop_class_next[BOP_NCLASS];
static int bop_class_built;
static int bop_class_chain(const char *name) {
  if (!bop_class_built) {
    for (int b = 0; b < BOP_CLASS_BUCKETS; b++) bop_class_head[b] = -1;
    for (int i = BOP_NCLASS - 1; i >= 0; i--) {
      unsigned b = sp_strhash(bop_class_rows[i].op.name) & (BOP_CLASS_BUCKETS - 1);
      bop_class_next[i] = bop_class_head[b];
      bop_class_head[b] = i;
    }
    bop_class_built = 1;
  }
  return bop_class_head[sp_strhash(name) & (BOP_CLASS_BUCKETS - 1)];
}

const char *bop_class_owner(const char *cls, const char *name) {
  if (!cls || !name) return NULL;
  int head = bop_class_chain(name);
  if (head < 0) return NULL;
  const char *a;
  for (int i = 0; (a = builtin_ancestor_at(cls, i)); i++)
    for (int k = head; k >= 0; k = bop_class_next[k])
      if (sp_streq(bop_class_rows[k].cls, a) && sp_streq(bop_class_rows[k].op.name, name)) return bop_class_rows[k].cls;
  return NULL;
}

int bop_class_name_kwless(const char *name) {
  if (!name) return 0;
  for (int k = bop_class_chain(name); k >= 0; k = bop_class_next[k])
    if (sp_streq(bop_class_rows[k].op.name, name) && !(bop_class_rows[k].op.flags & BOPF_KEYWORDS)) return 1;
  return 0;
}
int bop_class_keywords(const char *cls, const char *name) {
  if (!cls || !name) return -1;
  int kw = -1;
  for (int k = bop_class_chain(name); k >= 0; k = bop_class_next[k])
    if (sp_streq(bop_class_rows[k].cls, cls) && sp_streq(bop_class_rows[k].op.name, name))
      kw = kw > 0 || (bop_class_rows[k].op.flags & BOPF_KEYWORDS) ? 1 : 0;
  return kw;
}

const BuiltinClassOp *bop_class_find(const char *cls, const char *name, int argc, int has_block) {
  const char *own = bop_class_owner(cls, name);
  if (!own) return NULL;
  for (int k = bop_class_chain(name); k >= 0; k = bop_class_next[k]) {
    const BuiltinClassOp *r = &bop_class_rows[k];
    if (!sp_streq(r->cls, own) || !sp_streq(r->op.name, name)) continue;
    if ((sp_streq(own, cls) || !(r->op.flags & BOPF_OWN_CLASS)) && bop_row_fits(&r->op, argc, has_block)) return r;
  }
  return NULL;
}

/* Does a class-side row of cls's class method name decline a call of argc arguments with a block: the name has
   rows (IO's pipe, for_fd, new) and none fits that call with an emitter (IO.pipe's block form is a library
   method's, LR_PIPE_BLOCK's, renamed where the call binds the builtin, which a version entry's else arm does
   not). A name with no row (IO.open, File's and Dir's class methods) is lowered by its class's own emitters,
   which this does not ask: they take the block as the call written without a later def does. */
int bop_class_row_declines_block(const char *cls, const char *name, int argc) {
  if (!bop_class_owner(cls, name)) return 0;
  const BuiltinClassOp *r = bop_class_find(cls, name, argc, 1);
  return !r || r->op.emit == BOPE_NONE;
}

int bop_class_row_count(void) { return BOP_NCLASS; }
const BuiltinClassOp *bop_class_row(int i) { return i >= 0 && i < bop_class_row_count() ? &bop_class_rows[i] : NULL; }

/* Kernel's hand-lowered functions, one row per name and arity form: CRuby's arity (from the tables above;
   BOPF_ARM_COUNT where the emitter also renders counts outside it), the block form, the result where it is
   fixed (BOPF_INFERRED where it depends on the call's arguments), the facts a name list used to hold
   (BOPF_DIVERGES, BOPF_STDOUT; a call with no value a program reads has the result TY_VOID: puts, print, warn,
   printf, raise, and p and pp, which the late void typing takes, their value forms having arms of
   their own; require and require_relative answer a Boolean: the load pass's call answers true or false, and a
   call it leaves to the emitter, in a program that defines its own `require`, answers false, the features
   compiled in being loaded already), the emitter and the stage of the emission chain that renders it (emit_kernel_fn). The rows are a
   table of their own, apart from bop_rows, so that no plan answer that reads a row of BOP_KERNEL moves before
   the dispatch default renders them; they join bop_rows then. String and respond_to_missing? are in bop_rows. */
static const BuiltinOp bop_kernel_fn_rows[] = {
  { BOP_KERNEL, "Integer",           1, 2,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_CONV, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "Float",             1, 1,           BF_ANY,      TY_FLOAT,      BOPE_KERNEL_CONV, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "Array",             1, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_CONV, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "Hash",              1, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_CONV, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "Rational",          1, 2,           BF_ANY,      TY_RATIONAL,   BOPE_KERNEL_NUMERIC, NULL, 0, 0, BOPF_PRIVATE, 3 },
  { BOP_KERNEL, "Complex",           1, 2,           BF_ANY,      TY_COMPLEX,    BOPE_KERNEL_NUMERIC, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 3 },
  { BOP_KERNEL, "format",            1, BOP_ARGC_ANY, BF_ANY,      TY_STRING,     BOPE_KERNEL_FORMAT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "sprintf",           1, BOP_ARGC_ANY, BF_ANY,      TY_STRING,     BOPE_KERNEL_FORMAT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "rand",              0, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_RAND, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "srand",             0, 1,           BF_ANY,      TY_INT,        BOPE_KERNEL_RAND, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "gets",              0, 2,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_INPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "readline",          0, 2,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_INPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "readlines",         0, 3,           BF_ANY,      TY_STR_ARRAY,  BOPE_KERNEL_INPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "select",            1, 4,           BF_ANY,      TY_POLY,       BOPE_KERNEL_INPUT, NULL, 0, 0, BOPF_PRIVATE, 0 },
  { BOP_KERNEL, "sleep",             0, 1,           BF_ANY,      TY_INT,        BOPE_KERNEL_PROCESS, NULL, 0, 0, BOPF_PRIVATE, 0 },
  { BOP_KERNEL, "fork",              0, 0,           BF_ANY,      TY_INT,        BOPE_KERNEL_PROCESS, NULL, 0, 0, BOPF_PRIVATE, 0 },  /* blockless: the emitter and inference answer poly */
  { BOP_KERNEL, "at_exit",           0, 0,           BF_REQUIRED, TY_UNKNOWN,    BOPE_KERNEL_PROCESS, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "exit",              0, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_PROCESS, NULL, 0, 0, BOPF_PRIVATE | BOPF_DIVERGES | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "exit!",             0, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_PROCESS, NULL, 0, 0, BOPF_PRIVATE | BOPF_DIVERGES | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "abort",             0, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_PROCESS, NULL, 0, 0, BOPF_PRIVATE | BOPF_DIVERGES | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "__dir__",           0, 0,           BF_ANY,      TY_STRING,     BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE, 0 },
  { BOP_KERNEL, "__method__",        0, 0,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "__callee__",        0, 0,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "block_given?",      0, 0,           BF_ANY,      TY_BOOL,       BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 0 },
  { BOP_KERNEL, "global_variables",  0, 0,           BF_ANY,      TY_POLY_ARRAY, BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE, 0 },
  { BOP_KERNEL, "freeze",            0, 0,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 0 },
  { BOP_KERNEL, "frozen?",           0, 0,           BF_ANY,      TY_BOOL,       BOPE_KERNEL_INTROSPECT, NULL, 0, 0, BOPF_PRIVATE, 0 },
  { BOP_KERNEL, "puts",              0, BOP_ARGC_ANY, BF_ANY,      TY_VOID,       BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_STDOUT, 0 },
  { BOP_KERNEL, "print",             0, BOP_ARGC_ANY, BF_ANY,      TY_VOID,       BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_STDOUT, 0 },
  { BOP_KERNEL, "p",                 0, BOP_ARGC_ANY, BF_ANY,      TY_VOID,       BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_STDOUT, 0 },
  { BOP_KERNEL, "pp",                0, BOP_ARGC_ANY, BF_ANY,      TY_VOID,       BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_STDOUT, 0 },
  { BOP_KERNEL, "putc",              1, 1,           BF_ANY,      BOPR_ARG0,     BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_STDOUT, 0 },
  { BOP_KERNEL, "warn",              0, BOP_ARGC_ANY, BF_ANY,      TY_VOID,       BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV, 0 },
  { BOP_KERNEL, "printf",            0, BOP_ARGC_ANY, BF_ANY,      TY_VOID,       BOPE_KERNEL_OUTPUT, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV | BOPF_STDOUT, 0 },
  { BOP_KERNEL, "caller",            0, 2,           BF_ANY,      TY_STR_ARRAY,  BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE, 1 },
  { BOP_KERNEL, "caller_locations",  0, 2,           BF_ANY,      TY_POLY_ARRAY, BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE, 1 },
  { BOP_KERNEL, "eval",              1, 4,           BF_ANY,      TY_UNKNOWN,    BOPE_NONE, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 1 },
  { BOP_KERNEL, "loop",              0, 0,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 1 },
  { BOP_KERNEL, "catch",             0, 1,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE | BOPF_INFERRED, 1 },
  { BOP_KERNEL, "throw",             1, 2,           BF_ANY,      TY_UNKNOWN,    BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE | BOPF_DIVERGES | BOPF_ARM_COUNT, 1 },
  { BOP_KERNEL, "`",                 1, 1,           BF_NONE,     TY_STRING,     BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE, 1 },
  { BOP_KERNEL, "system",            1, BOP_ARGC_ANY, BF_ANY,      TY_POLY,       BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARGV, 1 },
  { BOP_KERNEL, "trap",              1, 2,           BF_ANY,      TY_POLY,       BOPE_KERNEL_FLOW, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 1 },
  { BOP_KERNEL, "raise",             0, 3,           BF_ANY,      TY_VOID,       BOPE_KERNEL_RAISE, NULL, 0, 0, BOPF_PRIVATE | BOPF_DIVERGES | BOPF_ARM_COUNT, 2 },
  { BOP_KERNEL, "fail",              0, 3,           BF_ANY,      TY_VOID,       BOPE_KERNEL_RAISE, NULL, 0, 0, BOPF_PRIVATE | BOPF_DIVERGES | BOPF_ARM_COUNT, 2 },
  { BOP_KERNEL, "require",           1, 1,           BF_ANY,      TY_BOOL,       BOPE_KERNEL_REQUIRE, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 4 },
  { BOP_KERNEL, "require_relative",  1, 1,           BF_ANY,      TY_BOOL,       BOPE_KERNEL_REQUIRE, NULL, 0, 0, BOPF_PRIVATE | BOPF_ARM_COUNT, 4 },
};
#define BOP_NKFN ((int)(sizeof bop_kernel_fn_rows / sizeof bop_kernel_fn_rows[0]))
enum { BOP_KFN_BUCKETS = 128 };
static int bop_kfn_head[BOP_KFN_BUCKETS], bop_kfn_next[BOP_NKFN];
static int bop_kfn_built;
static int bop_kfn_chain(const char *name) {
  if (!bop_kfn_built) {
    for (int b = 0; b < BOP_KFN_BUCKETS; b++) bop_kfn_head[b] = -1;
    for (int i = BOP_NKFN - 1; i >= 0; i--) {
      unsigned b = sp_strhash(bop_kernel_fn_rows[i].name) & (BOP_KFN_BUCKETS - 1);
      bop_kfn_next[i] = bop_kfn_head[b];
      bop_kfn_head[b] = i;
    }
    bop_kfn_built = 1;
  }
  return bop_kfn_head[sp_strhash(name) & (BOP_KFN_BUCKETS - 1)];
}

const BuiltinOp *bop_kernel_fn(const char *name, int argc, int has_block, int stage) {
  if (!name) return NULL;
  const BuiltinOp *arm = NULL;
  for (int i = bop_kfn_chain(name); i >= 0; i = bop_kfn_next[i]) {
    const BuiltinOp *r = &bop_kernel_fn_rows[i];
    if (r->name[0] != name[0] || !sp_streq(r->name, name) || (stage >= 0 && r->stage != stage)) continue;
    if (bop_row_fits(r, argc, has_block)) return r;
    if (!arm && (r->flags & BOPF_ARM_COUNT)) arm = r;
  }
  return arm;
}
const BuiltinOp *bop_kernel_fn_named(const char *name) {
  if (!name) return NULL;
  for (int i = bop_kfn_chain(name); i >= 0; i = bop_kfn_next[i])
    if (bop_kernel_fn_rows[i].name[0] == name[0] && sp_streq(bop_kernel_fn_rows[i].name, name)) return &bop_kernel_fn_rows[i];
  return NULL;
}
/* See builtin_ops.h. */
int bop_kernel_fn_passed_on(const char *name) {
  const BuiltinOp *r = bop_kernel_fn_named(name);
  if (!r) return name && sp_streq(name, "open");
  switch (r->emit) {
  case BOPE_KERNEL_FORMAT: case BOPE_KERNEL_RAND: case BOPE_KERNEL_INPUT: case BOPE_KERNEL_OUTPUT: return 1;
  case BOPE_KERNEL_PROCESS: return !sp_streq(name, "fork") && !sp_streq(name, "at_exit");
  default: return sp_streq(name, "system");
  }
}
const BuiltinOp *bop_kernel_fn_row(int i) { return i >= 0 && i < BOP_NKFN ? &bop_kernel_fn_rows[i] : NULL; }

int bop_row_count(void) { return (int)(sizeof bop_rows / sizeof bop_rows[0]); }
const BuiltinOp *bop_row(int i) { return i >= 0 && i < bop_row_count() ? &bop_rows[i] : NULL; }

const BuiltinOp *bop_find(TyKind rt, const char *name, int argc, int has_block) {
  return bop_find_arg(rt, name, argc, has_block, NULL, NULL);
}

int bop_answers_pair(TyKind rt, const char *name, int argc, int has_block) {
  const BuiltinOp *r = bop_find(rt, name, argc, has_block);
  return r && (r->flags & BOPF_PAIR) != 0;
}

unsigned bop_flags(TyKind rt, const char *name) {
  const BuiltinOp *r = bop_find(rt, name, 1, 0);
  return r ? r->flags : 0;
}

/* The rows of a name in bop_rows[] table order, through the name-keyed index
   built in bop_build_index(). A library's row says what CRuby's method takes
   only where its fact holds (builtin_library_fact_holds). The next row of
   `name` after row *i (-1 to start) whose library the program has, NULL past
   the last. */
static const BuiltinOp *bop_name_row_next(const char *name, int *i) {
  if (!name) return NULL;
  int k = *i < 0 ? bop_name_first(name) : (*i < BOP_NROWS ? bop_name_next[*i] : -1);
  while (k >= 0) {
    const BuiltinOp *r = &bop_rows[k];
    if (builtin_library_fact_holds(r->feature)) { *i = k; return r; }
    k = bop_name_next[k];
  }
  *i = BOP_NROWS;
  return NULL;
}

/* The flag is the method's, whatever its arguments: a `=~` whose rows
   answer for some argument kinds only, or a `gsub` with a block, which has
   no row of its own, reads the String as any other of its forms does. */
int bop_walks_recv(TyKind rt, const char *name) {
  if (!name) return 0;
  for (int i = bop_key_first(rt, name); i < BOP_NROWS; i++) {
    const BuiltinOp *r = &bop_rows[bop_index[i]];
    if (bop_cmp_key(rt, name, r) != 0) break;
    if ((r->flags & BOPF_WALKS_RECV) && builtin_library_fact_holds(r->feature)) return 1;
  }
  return 0;
}
static int bop_name_rows(const char *name, int want_kw) {
  const BuiltinOp *r;
  for (int i = -1; (r = bop_name_row_next(name, &i));)
    if (!!(r->flags & BOPF_KEYWORDS) == want_kw) return 1;
  return 0;
}
int bop_name_kwless(const char *name) { return bop_name_rows(name, 0); }
int bop_name_keywords(const char *name) { return bop_name_rows(name, 1); }

/* See builtin_ops.h. */
int bop_kernel_answers(const char *name, int argc, int has_block) {
  if (!name) return 0;
  if (argc >= 0) {
    const BuiltinOp *r = bop_find(BOP_KERNEL, name, argc, has_block);
    return r && !(r->flags & BOPF_INTERNAL);
  }
  for (int i = bop_key_first(BOP_KERNEL, name); i < BOP_NROWS; i++) {
    const BuiltinOp *r = &bop_rows[bop_index[i]];
    if (bop_cmp_key(BOP_KERNEL, name, r) != 0) break;
    if (!(r->flags & BOPF_INTERNAL)) return 1;
  }
  return 0;
}

/* Is the row a method of a builtin class below Object, one a send to a
   value of it reaches ahead of a top-level def: of a kind the core classes
   name (core_of_type: an IO's rows are every IO's, a File and a socket
   among them), or of every Array or Hash kind? Not Object's own surface
   (TY_POLY, BOP_KERNEL, BOP_IVAR_LESS), Module's (TY_CLASS,
   bop_class_answers), BasicObject's (BOPF_BASIC_OBJECT) or the compiler's
   own (BOPF_INTERNAL). */
static int bop_row_below_object(const BuiltinOp *r) {
  if ((r->flags & (BOPF_INTERNAL | BOPF_BASIC_OBJECT)) || r->recv == TY_CLASS) return 0;
  return r->recv == BOP_ANY_ARRAY || r->recv == BOP_ANY_HASH || core_of_type(r->recv) >= 0;
}

/* See builtin_ops.h. */
int bop_below_object_answers(const char *name) {
  const BuiltinOp *r;
  if (!name || builtin_object_method_known(name)) return 0;
  for (int i = -1; (r = bop_name_row_next(name, &i));)
    if (bop_row_below_object(r)) return 1;
  return 0;
}

int builtin_instance_name_known(const char *m);   /* builtin_names.c */
/* See builtin_ops.h. */
int bop_instance_answers(const char *name) {
  int i = -1;
  return !name || builtin_object_method_known(name) || builtin_instance_name_known(name) || bop_name_row_next(name, &i);
}

/* See builtin_ops.h. */
int bop_any_answers(const char *name) {
  int i = -1;
  return !name || builtin_object_method_known(name) || bop_core_name(name) || bop_name_row_next(name, &i);
}

/* See builtin_ops.h. */
int bop_class_answers(const char *name, int argc, int has_block) {
  const BuiltinOp *r = argc >= 0 ? bop_find(TY_CLASS, name, argc, has_block) : NULL;
  return r && !(r->flags & BOPF_PRIVATE);
}

/* See builtin_ops.h. */
int bop_class_reader(const char *name, int argc) {
  static const struct { const char *name; int argc; } readers[] = {
    { "hash", 0 }, { "frozen?", 0 }, { "itself", 0 }, { "nil?", 0 }, { "object_id", 0 }, { "display", 0 }, { "class", 0 },
    { "ancestors", 0 }, { "constants", 0 }, { "class_variables", 0 }, { "method_defined?", 1 },
    { "respond_to?", 1 }, { "is_a?", 1 }, { "instance_of?", 1 }, { NULL, 0 } };
  for (int i = 0; name && readers[i].name; i++)
    if (sp_streq(name, readers[i].name)) return argc == readers[i].argc;
  return 0;
}

/* See builtin_ops.h. */
BuiltinSingletonAt bop_builtin_singleton_at(const char *cls, const char *name, int argc, int blk) {
  BuiltinSingletonAt r = { BSA_UNKNOWN, 0 };
  if (!cls || !name || argc < 0 || is_object_base_name(cls) || is_new_name(name) || bop_class_answers(name, argc, 0) ||
      bop_class_answers(name, argc, 1))
    return r;
  BuiltinSingleton t = builtin_singleton(cls, name, BSG_CERTAIN | BSG_ANY);
  if (is_kernel_module_name(cls) && is_kernel_module_function(name)) {
    const BuiltinOp *bare = bop_kernel_fn(name, argc, 0, -1), *brow = bop_kernel_fn(name, argc, 1, -1);
    int fits0 = bare && bop_row_fits(bare, argc, 0), fits1 = brow && bop_row_fits(brow, argc, 1);
    const BuiltinOp *row = fits0 ? bare : fits1 ? brow : NULL;
    /* (the else arm is the call as a value, and its block a parameter: not a value type the entry's result cannot hold
       with a version's (Rational, Complex), nor a flow function that runs a literal block (loop, catch). A function
       whose value is its argument (p, putc) is the one argument's, at one argument) */
    int arg_value = row && (is_inspect_print(name) || row->result == BOPR_ARG0);
    if (is_frame_reading_function(name)) r.facts |= BSF_FRAME;
    else if (t.certain && row && (!blk || fits1) && (!arg_value || argc == 1) && row->result != TY_RATIONAL && row->result != TY_COMPLEX &&
             !(row->emit == BOPE_KERNEL_FLOW && !(row->flags & BOPF_DIVERGES)))
      r.answer = BSA_YES, r.facts |= BSF_KERNEL_FN | (fits1 && (blk || brow->block == BF_REQUIRED) ? BSF_BLOCK : 0) | (arg_value ? BSF_ARG_VALUE : 0);
    return r;
  }
  /* (a class method, its row the one of the class on its singleton chain that has it: File.foreach is IO's) */
  const SpAritySpec *row = is_kernel_module_name(cls) ? NULL : builtin_cmethod_row(cls, name);
  if (row) {
    if (t.certain) {
      char cnt[64] = "";
      if (!builtin_cmethod_takes_argc(row->cls, name, argc)) {
        /* (a count it does not take is told only where the arity table words CRuby's ArgumentError) */
        if (!builtin_arity_spec_row(row->cls, name, 1, 0, argc, cnt, sizeof cnt) || !cnt[0]) return r;
        r.facts |= BSF_BAD_COUNT;
      }
      /* (a block some call passes is told only where the row says what the builtin does with it: one it ignores
         without a word, which the else arm calls blockless, or one it runs, which the else arm hands on to the
         builtin's call, lowered as the call written without the def is, unless a class-side row declines it,
         bop_class_row_declines_block) */
      BlockUse use = blk ? builtin_cmethod_block_use(cls, name, NULL, NULL) : BU_IGNORES;
      if (use != BU_IGNORES && (use != BU_RUNS || bop_class_row_declines_block(cls, name, argc))) return r;
      r.answer = BSA_YES;
      if (use == BU_RUNS) r.facts |= BSF_BLOCK;
    }
    return r;
  }
  if (builtin_method_table_has(cls) && !t.any) r.answer = BSA_NO;
  return r;
}

const BuiltinOp *bop_find_arg(TyKind rt, const char *name, int argc, int has_block,
                              BopArgKind arg_of, const void *ud) {
  return bop_find_stage(rt, name, argc, has_block, 0, arg_of, ud, -1);
}
/* the first place in the sorted index of the rows of kind rt for `name`
   (BOP_NROWS, or a row of another key, when there are none) */
static int bop_key_first(TyKind rt, const char *name) {
  if (!bop_indexed) bop_build_index();
  if (bop_ht) {
    unsigned h = (((unsigned)rt * 2654435761u) ^ sp_strhash(name)) & bop_ht_mask;
    for (int lo; (lo = bop_ht[h]) >= 0; h = (h + 1) & bop_ht_mask) {
#ifdef SP_WORK_COUNT
      g_nt_work++;
#endif
      const BuiltinOp *r = &bop_rows[bop_index[lo]];
      if (r->recv == rt && sp_streq(r->name, name)) return lo;
    }
    return BOP_NROWS;
  }
  int lo = 0, hi = BOP_NROWS;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (bop_cmp_key(rt, name, &bop_rows[bop_index[mid]]) > 0) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}
/* The no-raise flags of the rows of kind rt for `name` that fit argc and whose first-argument kinds hold argk
   (TY_UNKNOWN when there is no argument). */
unsigned bop_no_raise(TyKind rt, const char *name, int argc, TyKind argk) {
  unsigned fl = 0;
  if (!name) return 0;
  for (int i = bop_key_first(rt, name); i < BOP_NROWS; i++) {
    const BuiltinOp *r = &bop_rows[bop_index[i]];
    if (bop_cmp_key(rt, name, r) != 0) break;
    if (!bop_row_fits(r, argc, 0)) continue;
    if (r->arg0 && (argc < 1 || !(r->arg0 & BOP_K(argk)))) continue;
    fl |= r->flags & (BOPF_NO_RAISE | BOPF_NO_RAISE_NILOK);
  }
  return fl;
}

const BuiltinOp *bop_find_stage(TyKind rt, const char *name, int argc, int has_block, int spread,
                                BopArgKind arg_of, const void *ud, int stage) {
  if (!name) return NULL;
  int lo = bop_key_first(rt, name);
  /* rows of one name differ by arity, block form or argument guard: take
     the first that fits */
  TyKind ak[2] = { TY_UNKNOWN, TY_UNKNOWN };
  int ak_known[2] = { 0, 0 };
  for (int i = lo; i < BOP_NROWS; i++) {
    const BuiltinOp *r = &bop_rows[bop_index[i]];
    if (bop_cmp_key(rt, name, r) != 0) break;
    if (stage >= 0 && r->stage != stage) continue;
    if (!bop_row_fits(r, argc, has_block) || ((r->flags & BOPF_SPREAD) && !spread)) continue;
    int ok = 1;
    for (int k = 0; k < 2 && ok; k++) {
      BopKinds want = k == 0 ? r->arg0 : r->arg1;
      if (!want) continue;
      if (!arg_of || argc <= k) { ok = 0; break; }
      if (!ak_known[k]) { ak[k] = arg_of(ud, k); ak_known[k] = 1; }
      /* an object kind has no bit (TY_OBJECT_BASE and up): no guard holds it */
      if ((unsigned)ak[k] >= 64 || !(want & BOP_K(ak[k]))) ok = 0;
    }
    if (ok) return r;
  }
  return NULL;
}

const BuiltinOp *bop_find_boxed(TyKind rt, const char *name, int argc, int has_block) {
  const BuiltinOp *op = bop_find(rt, name, argc, has_block);
  return op && (op->flags & BOPF_BOXED) ? op : NULL;
}

/* The kind whose rows a call on a receiver of kind rt reads: rt where rows
   cover it, else the family of its Array or Hash variant. */
TyKind bop_family_of(TyKind rt) {
  if (bop_covers(rt)) return rt;
  if (ty_is_array(rt)) return BOP_ANY_ARRAY;
  if (ty_is_hash(rt)) return BOP_ANY_HASH;
  return rt;
}

/* the flags of the row a call on a receiver of kind rt finds, the Array and
   Hash kinds through their family's rows */
static unsigned bop_call_flags(TyKind rt, const char *name, int argc, int has_block) {
  const BuiltinOp *op = bop_find(bop_family_of(rt), name, argc, has_block);
  return op ? op->flags : 0;
}

/* Does a row take a call of name and argc arguments on a receiver of kind rt,
   its Array or Hash variant through the family's rows? */
int bop_row_takes(TyKind rt, const char *name, int argc, int has_block) {
  return bop_find(bop_family_of(rt), name, argc, has_block) != NULL;
}

int bop_answers_self(TyKind rt, const char *name, int argc, int has_block) {
  return bop_call_flags(rt, name, argc, has_block) &
         (BOPF_SELF | BOPF_SELF_OR_NIL | BOPF_SELF_CLASS | BOPF_SELF_EXACT | BOPF_COPY_CLASS);
}

int bop_answers_recv(TyKind rt, const char *name, int argc, int has_block) {
  if (bop_answers_self(rt, name, argc, has_block) & (BOPF_SELF | BOPF_SELF_OR_NIL | BOPF_SELF_EXACT)) return 1;
  const IterRow *r = has_block ? iter_row_of(rt, name, argc) : NULL;
  return r && (r->answer == IA_RECV || r->answer == IA_BLOCKVALS_INPLACE);
}

int bop_boxed_answers_copy(const char *name, int argc) {
  static const TyKind fam[] = { TY_STRING, BOP_ANY_ARRAY, BOP_ANY_HASH };
  int copies = 0, other = 0;
  for (int i = 0; i < 3; i++) {
    const BuiltinOp *op = bop_find(fam[i], name, argc, 0);
    if (!op) continue;
    if (op->flags & BOPF_COPY_CLASS) copies |= 1 << i;
    else other = 1;
  }
  return !copies ? 0 : !other ? 1 : copies == 1 << 2 ? 2 : 0;
}

int iter_boxed_answers_recv(const char *name) {
  const IterRow *a = iter_row(BOP_ANY_ARRAY, name, 0, 0), *h = iter_row(BOP_ANY_HASH, name, 0, 0);
  return (a || h) && (!a || a->answer == IA_RECV) && (!h || h->answer == IA_RECV);
}

int iter_hands_recv(const char *name) {
  const IterRow *r = iter_row(BOP_ANY_RECV, name, 0, 0);
  return r && r->nyield == 1 && r->yield[0] == YS_RECV;
}

int bop_args_as_builtin(TyKind rt, const char *name, int argc, int has_block) {
  return (bop_call_flags(rt, name, argc, has_block) & BOPF_ARGS_BUILTIN) != 0;
}

TyKind bop_native_result(const BuiltinOp *op, TyKind rt) {
  switch ((int)op->result) {
  case (int)BOPR_SELF:      return rt;
  case (int)BOPR_HASH_VAL:  return ty_hash_val(rt);
  case (int)BOPR_HASH_KEYS: return ty_array_of(ty_hash_key(rt));
  case (int)BOPR_HASH_VALS: return ty_array_of(ty_hash_val(rt));
  case (int)BOPR_ELEM:      return ty_array_elem(rt);
  case (int)BOPR_HASH_KEY_OF: return rt == TY_SYM_POLY_HASH ? TY_SYMBOL : TY_POLY;
  case (int)BOPR_HASH_INVERT: return rt == TY_STR_STR_HASH ? TY_STR_STR_HASH : TY_POLY_POLY_HASH;
  case (int)BOPR_ARRAY_SUM: return rt == TY_INT_ARRAY ? TY_UNKNOWN : fold_sum_type(TY_INT, ty_array_elem(rt), 0);
  case (int)BOPR_ARRAY_INDEX: return TY_INT;
  case (int)BOPR_ARRAY_TUPLES: return rt == TY_POLY_ARRAY ? TY_POLY_ARRAY : TY_ENUMERATOR;
  case (int)BOPR_ASSOC: {
    /* the matching sub-array of a poly array; an array of numbers, Strings,
       Symbols or booleans holds no Array to match: the boxed nil
       emit_op_array_assoc answers. Any other array states no kind. */
    if (rt == TY_POLY_ARRAY) return TY_POLY_ARRAY;
    TyKind et = ty_array_elem(rt);
    return et == TY_INT || et == TY_FLOAT || et == TY_STRING || et == TY_SYMBOL || et == TY_BOOL
           ? TY_POLY : TY_UNKNOWN;
  }
  /* the operands' kinds decide these (bop_result_args) */
  case (int)BOPR_ARRAY_PLUS:
  case (int)BOPR_ARRAY_SETOP:
  case (int)BOPR_ARG0:
  case (int)BOPR_ARG1:
  case (int)BOPR_ARG_LAST:
  case (int)BOPR_HASH_REPLACE:
  case (int)BOPR_ARRAY_SUM_SEED:
  case (int)BOPR_HASH_STORE: return TY_UNKNOWN;
  default:                  return op->result;
  }
}

TyKind bop_native_result_args(const BuiltinOp *op, TyKind rt, int argc, BopArgKind arg_of, const void *ud, int facts) {
  switch ((int)op->result) {
  case (int)BOPR_ARRAY_SUM_SEED:
    return argc == 1 ? fold_sum_type(arg_of(ud, 0), ty_array_elem(rt), facts & BOPX_PROMOTE) : TY_UNKNOWN;
  case (int)BOPR_ARRAY_TUPLES:
    return rt == TY_POLY_ARRAY && !(facts & BOPX_KEPT) ? TY_ENUMERATOR : bop_native_result(op, rt);
  case (int)BOPR_ARRAY_INDEX:
    return (facts & BOPX_BOXED_USE) && (ty_is_prim_array(rt) ||
                                        rt == TY_STR_RANGE)
           ? TY_POLY : bop_native_result(op, rt);
  case (int)BOPR_ARRAY_PLUS:
  case (int)BOPR_ARRAY_SETOP:
    break;
  case (int)BOPR_ARG0:
    return argc >= 1 ? arg_of(ud, 0) : TY_UNKNOWN;
  case (int)BOPR_ARG1:
    return argc >= 2 ? arg_of(ud, 1) : TY_UNKNOWN;
  case (int)BOPR_ARG_LAST:
    return argc >= 1 ? arg_of(ud, argc - 1) : TY_UNKNOWN;
  case (int)BOPR_HASH_REPLACE: {
    /* other of the receiver's own variant keeps the receiver's kind; a
       Hash of another variant, or a boxed one (whichever variant it really
       holds), widens the receiver's slot to the general hash */
    if (argc < 1) return TY_UNKNOWN;
    if (facts & BOPX_TO_HASH_OTHER) return TY_POLY_POLY_HASH;
    TyKind a0 = arg_of(ud, 0);
    return (ty_is_hash(a0) || a0 == TY_POLY) && a0 != rt ? TY_POLY_POLY_HASH : rt;
  }
  case (int)BOPR_HASH_STORE:
    return argc >= 2 ? ty_unify(arg_of(ud, 1), ty_hash_val(rt)) : TY_UNKNOWN;
  default:
    return bop_native_result(op, rt);
  }
  if (argc < 1) return TY_UNKNOWN;
  /* An Array of the receiver's kind, or an untyped operand (an empty
     literal), keeps the receiver's kind; another Array's kind gives the
     poly array. A boxed operand is coerced at run time: + is then boxed and
     the set operations give a poly array. Any other operand raises: no kind.
     + takes one operand; the named set operations fold over all of them,
     the result being the receiver's kind only if every operand keeps it. */
  if (op->result == BOPR_ARRAY_PLUS) {
    TyKind a0 = arg_of(ud, 0);
    if (a0 == rt || a0 == TY_UNKNOWN) return rt;
    if (ty_is_array(a0)) return TY_POLY_ARRAY;
    return a0 == TY_POLY ? TY_POLY : TY_UNKNOWN;
  }
  int same = 1, boxable = 1;
  for (int j = 0; j < argc; j++) {
    TyKind aj = arg_of(ud, j);
    if (aj == rt || aj == TY_UNKNOWN) continue;
    same = 0;
    if (!ty_is_array(aj) && aj != TY_POLY) boxable = 0;
  }
  return same ? rt : boxable ? TY_POLY_ARRAY : TY_UNKNOWN;
}

TyKind bop_result(const BuiltinOp *op, TyKind rt) {
  return bop_native_result(op, rt);
}

TyKind bop_result_args(const BuiltinOp *op, TyKind rt, int argc, BopArgKind arg_of, const void *ud, int facts) {
  return bop_native_result_args(op, rt, argc, arg_of, ud, facts);
}

int bop_covers(TyKind rt) {
  if (!bop_indexed) bop_build_index();
  int lo = 0, hi = BOP_NROWS;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (bop_rows[bop_index[mid]].recv < rt) lo = mid + 1;
    else hi = mid;
  }
  return lo < BOP_NROWS && bop_rows[bop_index[lo]].recv == rt;
}

/* ---- Which values a builtin call answers and keeps (#6765) ---- */

typedef struct { TyKind fam; const char *name; unsigned char share, generated; } BopShareRow;

static const BopShareRow bop_share_rows[] = {
  /* Exact names from CRuby observations leave unobserved names unknown. */
  /* A String method copies the bytes of a String argument and answers a
     String of its own, except the ones that answer the receiver itself
     (str_self_call names the rest of them). A block a String method runs
     is handed substrings, which are new Strings. */
  { TY_STRING, "<<",         BSH_RECV },
  { TY_STRING, "concat",     BSH_RECV },
  { TY_STRING, "prepend",    BSH_RECV },
  { TY_STRING, "insert",     BSH_RECV },
  { TY_STRING, "replace",    BSH_RECV },
  { TY_STRING, "+@",         BSH_RECV },
  { TY_STRING, "freeze",     BSH_RECV },
  { TY_STRING, "itself",     BSH_RECV },
  { TY_STRING, "-@",         BSH_FROZEN },
  { TY_STRING, "dedup",      BSH_FROZEN },
  { TY_STRING, "dup",        BSH_PURE },
  { TY_STRING, "clone",      BSH_PURE },
  { TY_STRING, "clamp",      BSH_CLAMP },
  /* Explicit rows also describe a String read through a box. */
  { TY_STRING, "delete_prefix", BSH_PURE },
  { TY_STRING, "delete_suffix", BSH_PURE },
  /* the bang methods answer the receiver itself (or nil when nothing
     changed): `r = s.strip!` names s's String (slice! answers what it cut) */
  { TY_STRING, "capitalize!", BSH_RECV },
  { TY_STRING, "chomp!",     BSH_RECV },
  { TY_STRING, "chop!",      BSH_RECV },
  { TY_STRING, "delete!",    BSH_RECV },
  { TY_STRING, "delete_prefix!", BSH_RECV },
  { TY_STRING, "delete_suffix!", BSH_RECV },
  { TY_STRING, "downcase!",  BSH_RECV },
  { TY_STRING, "encode!",    BSH_RECV },
  { TY_STRING, "lstrip!",    BSH_RECV },
  { TY_STRING, "next!",      BSH_RECV },
  { TY_STRING, "reverse!",   BSH_RECV },
  { TY_STRING, "rstrip!",    BSH_RECV },
  { TY_STRING, "scrub!",     BSH_RECV },
  { TY_STRING, "squeeze!",   BSH_RECV },
  { TY_STRING, "strip!",     BSH_RECV },
  { TY_STRING, "succ!",      BSH_RECV },
  { TY_STRING, "swapcase!",  BSH_RECV },
  { TY_STRING, "tr!",        BSH_RECV },
  { TY_STRING, "tr_s!",      BSH_RECV },
  { TY_STRING, "unicode_normalize!", BSH_RECV },
  { TY_STRING, "upcase!",    BSH_RECV },

  /* An Array: what it answers out of its elements, and what it stores. A
     name no row covers stores every argument and answers anything the
     receiver holds (the BOP_ANY_ARRAY default, read by the analysis). */
  { BOP_ANY_ARRAY, "[]",        BSH_ELEM },
  { BOP_ANY_ARRAY, "at",        BSH_ELEM },
  { BOP_ANY_ARRAY, "dig",       BSH_ELEM },
  { BOP_ANY_ARRAY, "fetch",     BSH_FETCH },
  { BOP_ANY_ARRAY, "first",     BSH_ELEM_N },
  { BOP_ANY_ARRAY, "last",      BSH_ELEM_N },
  { BOP_ANY_ARRAY, "pop",       BSH_ELEM_N },
  { BOP_ANY_ARRAY, "shift",     BSH_ELEM_N },
  { BOP_ANY_ARRAY, "sample",    BSH_ELEM_N },
  { BOP_ANY_ARRAY, "delete",    BSH_FETCH },
  { BOP_ANY_ARRAY, "delete_at", BSH_ELEM },
  { BOP_ANY_ARRAY, "slice!",    BSH_ELEM_N },
  { BOP_ANY_ARRAY, "slice",     BSH_ELEM_N },
  { BOP_ANY_ARRAY, "push",      BSH_STORE_ALL },
  { BOP_ANY_ARRAY, "<<",        BSH_STORE_ALL },
  { BOP_ANY_ARRAY, "append",    BSH_STORE_ALL },
  { BOP_ANY_ARRAY, "unshift",   BSH_STORE_ALL },
  { BOP_ANY_ARRAY, "prepend",   BSH_STORE_ALL },
  { BOP_ANY_ARRAY, "[]=",       BSH_STORE_LAST },
  { BOP_ANY_ARRAY, "insert",    BSH_STORE_TAIL },
  { BOP_ANY_ARRAY, "fill",      BSH_FILL },
  { BOP_ANY_ARRAY, "concat",    BSH_MERGE },
  { BOP_ANY_ARRAY, "replace",   BSH_MERGE },
  { BOP_ANY_ARRAY, "+",         BSH_MERGE },
  { BOP_ANY_ARRAY, "|",         BSH_MERGE },
  { BOP_ANY_ARRAY, "union",     BSH_MERGE },
  { BOP_ANY_ARRAY, "zip",       BSH_MERGE },
  { BOP_ANY_ARRAY, "product",   BSH_MERGE },
  { BOP_ANY_ARRAY, "-",         BSH_SUB },
  { BOP_ANY_ARRAY, "&",         BSH_SUB },
  { BOP_ANY_ARRAY, "difference", BSH_SUB },
  { BOP_ANY_ARRAY, "intersection", BSH_SUB },
  { BOP_ANY_ARRAY, "*",         BSH_SUB },
  { BOP_ANY_ARRAY, "compact",   BSH_SUB },
  { BOP_ANY_ARRAY, "compact!",  BSH_SUB },
  { BOP_ANY_ARRAY, "flatten",   BSH_FLATTEN },
  { BOP_ANY_ARRAY, "flatten!",  BSH_FLATTEN },
  { BOP_ANY_ARRAY, "reverse",   BSH_SUB },
  { BOP_ANY_ARRAY, "reverse!",  BSH_SUB },
  { BOP_ANY_ARRAY, "rotate",    BSH_SUB },
  { BOP_ANY_ARRAY, "rotate!",   BSH_SUB },
  { BOP_ANY_ARRAY, "shuffle",   BSH_SUB },
  { BOP_ANY_ARRAY, "shuffle!",  BSH_SUB },
  { BOP_ANY_ARRAY, "take",      BSH_SUB },
  { BOP_ANY_ARRAY, "drop",      BSH_SUB },
  { BOP_ANY_ARRAY, "values_at", BSH_SUB },
  { BOP_ANY_ARRAY, "dup",       BSH_SUB },
  { BOP_ANY_ARRAY, "clone",     BSH_SUB },
  { BOP_ANY_ARRAY, "to_a",      BSH_SUB },
  { BOP_ANY_ARRAY, "entries",   BSH_SUB },
  { BOP_ANY_ARRAY, "transpose", BSH_SUB },
  { BOP_ANY_ARRAY, "sum",       BSH_SUM },
  { BOP_ANY_ARRAY, "join",      BSH_PURE },
  { BOP_ANY_ARRAY, "pack",      BSH_PACK },
  { BOP_ANY_ARRAY, "to_s",      BSH_PURE },
  { BOP_ANY_ARRAY, "inspect",   BSH_PURE },
  { BOP_ANY_ARRAY, "include?",  BSH_PURE },
  { BOP_ANY_ARRAY, "member?",   BSH_PURE },
  { BOP_ANY_ARRAY, "index",     BSH_QUERY },
  { BOP_ANY_ARRAY, "find_index", BSH_QUERY },
  { BOP_ANY_ARRAY, "bsearch_index", BSH_QUERY },   /* an index, or without a block an Enumerator over the receiver */
  { BOP_ANY_ARRAY, "rindex",    BSH_QUERY },
  { BOP_ANY_ARRAY, "size",      BSH_PURE },
  { BOP_ANY_ARRAY, "length",    BSH_PURE },
  { BOP_ANY_ARRAY, "empty?",    BSH_PURE },
  { BOP_ANY_ARRAY, "==",        BSH_PURE },
  { BOP_ANY_ARRAY, "!=",        BSH_PURE },
  { BOP_ANY_ARRAY, "eql?",      BSH_PURE },
  { BOP_ANY_ARRAY, "<=>",       BSH_PURE },
  { BOP_ANY_ARRAY, "hash",      BSH_PURE },
  { BOP_ANY_ARRAY, "frozen?",   BSH_PURE },
  { BOP_ANY_ARRAY, "clear",     BSH_RECV },

  /* A Hash: a String key is dup'd and frozen as it is stored, so only the
     values are elements; keys and key queries answer fresh Strings. */
  { BOP_ANY_HASH, "[]",         BSH_ELEM },
  { BOP_ANY_HASH, "dig",        BSH_ELEM },
  /* the default value, or what the default proc answers for the key */
  { BOP_ANY_HASH, "default",    BSH_ELEM },
  { BOP_ANY_HASH, "fetch",      BSH_FETCH },
  { BOP_ANY_HASH, "delete",     BSH_FETCH },
  { BOP_ANY_HASH, "shift",      BSH_SUB },
  { BOP_ANY_HASH, "values",     BSH_SUB },
  { BOP_ANY_HASH, "values_at",  BSH_SUB },
  { BOP_ANY_HASH, "fetch_values", BSH_UNKNOWN },
  { BOP_ANY_HASH, "to_a",       BSH_SUB },
  { BOP_ANY_HASH, "dup",        BSH_SUB },
  { BOP_ANY_HASH, "clone",      BSH_SUB },
  { BOP_ANY_HASH, "invert",     BSH_SUB },
  { BOP_ANY_HASH, "compact",    BSH_SUB },
  { BOP_ANY_HASH, "slice",      BSH_SUB },
  { BOP_ANY_HASH, "except",     BSH_SUB },
  { BOP_ANY_HASH, "first",      BSH_SUB },
  { BOP_ANY_HASH, "[]=",        BSH_STORE_LAST },
  { BOP_ANY_HASH, "store",      BSH_STORE_LAST },
  { BOP_ANY_HASH, "default=",   BSH_STORE_LAST },
  { BOP_ANY_HASH, "merge",      BSH_MERGE },
  { BOP_ANY_HASH, "merge!",     BSH_MERGE },
  { BOP_ANY_HASH, "update",     BSH_MERGE },
  { BOP_ANY_HASH, "replace",    BSH_MERGE },
  { BOP_ANY_HASH, "sum",        BSH_SUM },
  { BOP_ANY_HASH, "keys",       BSH_PURE },
  { BOP_ANY_HASH, "key",        BSH_PURE },
  { BOP_ANY_HASH, "key?",       BSH_PURE },
  { BOP_ANY_HASH, "has_key?",   BSH_PURE },
  { BOP_ANY_HASH, "include?",   BSH_PURE },
  { BOP_ANY_HASH, "member?",    BSH_PURE },
  { BOP_ANY_HASH, "value?",     BSH_PURE },
  { BOP_ANY_HASH, "has_value?", BSH_PURE },
  { BOP_ANY_HASH, "size",       BSH_PURE },
  { BOP_ANY_HASH, "length",     BSH_PURE },
  { BOP_ANY_HASH, "empty?",     BSH_PURE },
  { BOP_ANY_HASH, "to_s",       BSH_PURE },
  { BOP_ANY_HASH, "inspect",    BSH_PURE },
  { BOP_ANY_HASH, "==",         BSH_PURE },
  { BOP_ANY_HASH, "!=",         BSH_PURE },
  { BOP_ANY_HASH, "hash",       BSH_PURE },
  { BOP_ANY_HASH, "frozen?",    BSH_PURE },
  { BOP_ANY_HASH, "clear",      BSH_RECV },

  /* A Time's text forms answer a new String; named here so a boxed
     receiver's builtin arm reads them too (sh_boxed_builtin_row): no other
     builtin has these names, and a program's own (Date#iso8601 in the date
     package) is a user target, asked apart. */
  { TY_TIME, "iso8601",    BSH_PURE },
  { TY_TIME, "xmlschema",  BSH_PURE },
  { TY_TIME, "httpdate",   BSH_PURE },
  { TY_TIME, "rfc2822",    BSH_PURE },
  { TY_TIME, "rfc822",     BSH_PURE },
  { TY_TIME, "ctime",      BSH_PURE },
  { TY_TIME, "asctime",    BSH_PURE },
  { TY_TIME, "strftime",   BSH_PURE },

  /* An IO copies what it writes and answers new Strings for what it reads;
     the buffer forms of the reads fill their second argument in place. */
  { TY_IO, "read",         BSH_FILL1 },
  { TY_IO, "readpartial",  BSH_FILL1 },
  { TY_IO, "sysread",      BSH_FILL1 },
  { TY_IO, "read_nonblock", BSH_FILL1 },
  { TY_IO, "ioctl",        BSH_FILL1 },
  { TY_IO, "pread",        BSH_FILL2 },
  { TY_IO, "<<",           BSH_RECV },
  { TY_IO, "flush",        BSH_RECV },
  { TY_IO, "binmode",      BSH_RECV },
  { TY_IO, "reopen",       BSH_RECV },
  { TY_IO, "set_encoding", BSH_RECV },
  /* These calls keep no caller String, also on a boxed IO or Dir. */
  { TY_IO, "write",        BSH_PURE },
  { TY_IO, "gets",         BSH_PURE },
  { TY_IO, "path",         BSH_PURE },
  { TY_IO, "to_path",      BSH_PURE },

  /* The scalars copy whatever String they are handed; their iterators hand
     a block numbers or new Strings. */
  { TY_CLASS,       "name", BSH_FROZEN },   /* Module#name: a frozen String */
  /* File.open and Dir.open with a block hand it the handle they open and
     answer its value */
  { TY_CLASS,       "open", BSH_ITER_THEN },
  /* Dir's and Process's class methods read the Strings they are handed
     and keep none; Dir.pwd, glob and children answer new Strings */
  { TY_CLASS,       "pwd", BSH_PURE },
  { TY_CLASS,       "getwd", BSH_PURE },
  { TY_CLASS,       "glob", BSH_PURE },
  { TY_CLASS,       "children", BSH_PURE },
  { TY_CLASS,       "entries", BSH_PURE },
  { TY_CLASS,       "mkdir", BSH_PURE },
  { TY_CLASS,       "rmdir", BSH_PURE },
  { TY_CLASS,       "exist?", BSH_PURE },
  { TY_CLASS,       "spawn", BSH_PURE },
  { TY_CLASS,       "waitpid2", BSH_PURE },
  { TY_CLASS,       "pid", BSH_PURE },
  { TY_CLASS,       "allocate", BSH_PURE },
  /* Regexp.escape and its alias quote answer a new String, also for a
     String with nothing to escape */
  { TY_CLASS,       "escape", BSH_PURE },
  { TY_CLASS,       "quote", BSH_PURE },

  /* An OpenStruct's fields are its elements; a field's reader and writer
     (`os.name`, `os.name = s`) are read as `[]` and `[]=`. each_pair has
     no row: it is a walk of the member table by then (desugar_ostruct_walk). */
  { TY_OPENSTRUCT, "[]",          BSH_ELEM },
  { TY_OPENSTRUCT, "dig",         BSH_ELEM },
  { TY_OPENSTRUCT, "delete_field", BSH_FETCH },
  { TY_OPENSTRUCT, "[]=",         BSH_STORE_LAST },
  { TY_OPENSTRUCT, "to_h",        BSH_UNKNOWN },

  /* Kernel's functions. A name with no row (raise, throw, define_method,
     lambda, ...) is not followed. throw now has an argument-answer row. */
  { BOP_KERNEL, "__env_to_h", BSH_PURE },
  { BOP_KERNEL, "__core_extend", BSH_PURE },
  { BOP_KERNEL, "__core_extended", BSH_PURE },
  { BOP_KERNEL, "__ostruct_member_p", BSH_PURE },
  { BOP_KERNEL, "__ostruct_table", BSH_ARGS },
  { BOP_KERNEL, "__ostruct_walked", BSH_ARGS },
  { BOP_KERNEL, "__ostruct_pair_enum", BSH_ARGS },
  { BOP_KERNEL, "__env_value", BSH_PURE },
  { BOP_KERNEL, "puts",     BSH_PURE },
  { BOP_KERNEL, "print",    BSH_PURE },
  { BOP_KERNEL, "printf",   BSH_PURE },
  { BOP_KERNEL, "sprintf",  BSH_PURE },
  { BOP_KERNEL, "format",   BSH_PURE },
  { BOP_KERNEL, "warn",     BSH_PURE },
  { BOP_KERNEL, "require",  BSH_PURE },
  { BOP_KERNEL, "require_relative", BSH_PURE },
  { BOP_KERNEL, "exit",     BSH_PURE },
  { BOP_KERNEL, "exit!",    BSH_PURE },
  { BOP_KERNEL, "abort",    BSH_CALL }, /* SystemExit keeps the message */
  { BOP_KERNEL, "sleep",    BSH_PURE },
  { BOP_KERNEL, "rand",     BSH_PURE },
  { BOP_KERNEL, "srand",    BSH_PURE },
  { BOP_KERNEL, "Integer",  BSH_PURE },
  { BOP_KERNEL, "Float",    BSH_PURE },
  { BOP_KERNEL, "Rational", BSH_PURE },
  { BOP_KERNEL, "Complex",  BSH_PURE },
  { BOP_KERNEL, "gets",     BSH_PURE },
  { BOP_KERNEL, "system",   BSH_PURE },
  { BOP_KERNEL, "`",        BSH_PURE },
  { BOP_KERNEL, "block_given?", BSH_PURE },
  { BOP_KERNEL, "frozen?",  BSH_PURE },
  { BOP_KERNEL, "freeze",   BSH_RECV },
  /* throw compares the tag and hands its value to catch. */
  { BOP_KERNEL, "throw",    BSH_FETCH },
  { BOP_KERNEL, "p",        BSH_ARGS },
  { BOP_KERNEL, "pp",       BSH_ARGS },
  { BOP_KERNEL, "String",   BSH_ARGS },
  { BOP_KERNEL, "Array",    BSH_ARRAY_OF },
  { BOP_KERNEL, "define_method", BSH_METHOD_REF },
  { BOP_KERNEL, "method",   BSH_METHOD_REF },
  { BOP_KERNEL, "instance_variable_get", BSH_IVAR_GET },
  { BOP_KERNEL, "instance_variable_set", BSH_IVAR_SET },
  { BOP_KERNEL, "instance_exec", BSH_EXEC },
  { BOP_KERNEL, "instance_eval", BSH_EXEC },
  { BOP_KERNEL, "class_exec",  BSH_EXEC },
  { BOP_KERNEL, "class_eval",  BSH_EXEC },

  /* Object's own methods, on any receiver */
  { BOP_ANY_RECV, "==",          BSH_PURE },
  { BOP_ANY_RECV, "!=",          BSH_PURE },
  { BOP_ANY_RECV, "!",           BSH_PURE },
  { BOP_ANY_RECV, "equal?",      BSH_PURE },
  { BOP_ANY_RECV, "eql?",        BSH_PURE },
  { BOP_ANY_RECV, "hash",        BSH_PURE },
  { BOP_ANY_RECV, "is_a?",       BSH_PURE },
  { BOP_ANY_RECV, "kind_of?",    BSH_PURE },
  { BOP_ANY_RECV, "instance_of?", BSH_PURE },
  { BOP_ANY_RECV, "respond_to?", BSH_PURE },
  { BOP_ANY_RECV, "nil?",        BSH_PURE },
  { BOP_ANY_RECV, "frozen?",     BSH_PURE },
  { BOP_ANY_RECV, "class",       BSH_PURE },
  { BOP_ANY_RECV, "object_id",   BSH_PURE },
  { BOP_ANY_RECV, "inspect",     BSH_PURE },
  /* only a Symbol answers id2name, with a new String */
  { BOP_ANY_RECV, "id2name",     BSH_PURE },
  { BOP_ANY_RECV, "to_s",        BSH_PURE },
  { BOP_ANY_RECV, "display",     BSH_PURE },
  { BOP_ANY_RECV, "instance_variables", BSH_PURE },
  { BOP_ANY_RECV, "instance_variable_defined?", BSH_PURE },
  { BOP_ANY_RECV, "===",         BSH_PURE },
  { BOP_ANY_RECV, "=~",          BSH_PURE },
  { BOP_ANY_RECV, "<=>",         BSH_PURE },
  { BOP_ANY_RECV, "freeze",      BSH_RECV },
  { BOP_ANY_RECV, "itself",      BSH_RECV },
  { BOP_ANY_RECV, "clamp",       BSH_CLAMP }, /* the receiver or a bound */
  { BOP_ANY_RECV, "sum",         BSH_ARGS }, /* an empty fold keeps its seed */
  { BOP_ANY_RECV, "zip",         BSH_MERGE },
  { BOP_ANY_RECV, "dup",         BSH_RECV },
  { BOP_ANY_RECV, "clone",       BSH_RECV },
  { BOP_ANY_RECV, "method",      BSH_METHOD_REF },
  { BOP_ANY_RECV, "public_method", BSH_METHOD_REF },
  { BOP_ANY_RECV, "singleton_method", BSH_METHOD_REF },
  { BOP_ANY_RECV, "instance_method", BSH_METHOD_REF },
  { BOP_ANY_RECV, "define_method", BSH_METHOD_REF },
  { BOP_ANY_RECV, "define_singleton_method", BSH_METHOD_REF },
  { BOP_ANY_RECV, "instance_variable_get", BSH_IVAR_GET },
  { BOP_ANY_RECV, "instance_variable_set", BSH_IVAR_SET },
  { BOP_ANY_RECV, "instance_exec", BSH_EXEC },
  { BOP_ANY_RECV, "instance_eval", BSH_EXEC },
  { BOP_ANY_RECV, "class_exec",  BSH_EXEC },
  { BOP_ANY_RECV, "class_eval",  BSH_EXEC },
  { BOP_ANY_RECV, "module_exec", BSH_EXEC },
  { BOP_ANY_RECV, "module_eval", BSH_EXEC },
  { BOP_ANY_RECV, "new",         BSH_NEW },

  /* Formatting an exception makes text of its own. */
  { TY_EXCEPTION, "detailed_message", BSH_PURE },

  /* A builtin class's constructor keeps what it is handed in the container
     it answers. (An exception keeps its message, which #message hands back
     as what the analysis does not follow, as for a user exception class.) */
  { BOP_CLASS_NEW, "Array",      BSH_NEW_FILL },
  { BOP_CLASS_NEW, "Hash",       BSH_NEW_DEFAULT },
  { BOP_CLASS_NEW, "Enumerator", BSH_NEW_YIELDER },
  { BOP_CLASS_NEW, "OpenStruct", BSH_NEW_FIELDS },

  /* File's path methods answer a new String and keep none of their
     arguments */
  { BOP_FILE_CLASS, "join",        BSH_PURE },
  { BOP_FILE_CLASS, "basename",    BSH_PURE },
  { BOP_FILE_CLASS, "dirname",     BSH_PURE },
  { BOP_FILE_CLASS, "extname",     BSH_PURE },
  { BOP_FILE_CLASS, "expand_path", BSH_PURE },
  { BOP_FILE_CLASS, "absolute_path", BSH_PURE },
  { BOP_FILE_CLASS, "realpath",    BSH_PURE },
  { BOP_FILE_CLASS, "realdirpath", BSH_PURE },
  { BOP_FILE_CLASS, "readlink",    BSH_PURE },
  { BOP_FILE_CLASS, "path",        BSH_FROZEN },   /* a new frozen String */
  /* File's reads answer a new String; its writes, tests and file
     operations read the Strings they are handed and keep none */
  { BOP_FILE_CLASS, "read",        BSH_PURE },
  { BOP_FILE_CLASS, "binread",     BSH_PURE },
  { BOP_FILE_CLASS, "write",       BSH_PURE },
  { BOP_FILE_CLASS, "binwrite",    BSH_PURE },
  { BOP_FILE_CLASS, "exist?",      BSH_PURE },
  { BOP_FILE_CLASS, "file?",       BSH_PURE },
  { BOP_FILE_CLASS, "directory?",  BSH_PURE },
  { BOP_FILE_CLASS, "symlink?",    BSH_PURE },
  { BOP_FILE_CLASS, "executable?", BSH_PURE },
  { BOP_FILE_CLASS, "blockdev?",         BSH_PURE },
  { BOP_FILE_CLASS, "chardev?",          BSH_PURE },
  { BOP_FILE_CLASS, "empty?",            BSH_PURE },
  { BOP_FILE_CLASS, "executable_real?",  BSH_PURE },
  { BOP_FILE_CLASS, "grpowned?",         BSH_PURE },
  { BOP_FILE_CLASS, "identical?",        BSH_PURE },
  { BOP_FILE_CLASS, "owned?",            BSH_PURE },
  { BOP_FILE_CLASS, "pipe?",             BSH_PURE },
  { BOP_FILE_CLASS, "readable?",         BSH_PURE },
  { BOP_FILE_CLASS, "readable_real?",    BSH_PURE },
  { BOP_FILE_CLASS, "setgid?",           BSH_PURE },
  { BOP_FILE_CLASS, "setuid?",           BSH_PURE },
  { BOP_FILE_CLASS, "size",              BSH_PURE },
  { BOP_FILE_CLASS, "size?",             BSH_PURE },
  { BOP_FILE_CLASS, "socket?",           BSH_PURE },
  { BOP_FILE_CLASS, "sticky?",           BSH_PURE },
  { BOP_FILE_CLASS, "world_readable?",   BSH_PURE },
  { BOP_FILE_CLASS, "world_writable?",   BSH_PURE },
  { BOP_FILE_CLASS, "writable?",         BSH_PURE },
  { BOP_FILE_CLASS, "writable_real?",    BSH_PURE },
  { BOP_FILE_CLASS, "zero?",             BSH_PURE },
  { BOP_FILE_CLASS, "mtime",       BSH_PURE },
  { BOP_FILE_CLASS, "delete",      BSH_PURE },
  { BOP_FILE_CLASS, "unlink",      BSH_PURE },
  { BOP_FILE_CLASS, "rename",      BSH_PURE },

  /* FileTest exposes only the path tests, including their numeric answers. */
  { BOP_FILETEST, "blockdev?",           BSH_PURE },
  { BOP_FILETEST, "chardev?",            BSH_PURE },
  { BOP_FILETEST, "directory?",          BSH_PURE },
  { BOP_FILETEST, "empty?",              BSH_PURE },
  { BOP_FILETEST, "executable?",         BSH_PURE },
  { BOP_FILETEST, "executable_real?",    BSH_PURE },
  { BOP_FILETEST, "exist?",              BSH_PURE },
  { BOP_FILETEST, "file?",               BSH_PURE },
  { BOP_FILETEST, "grpowned?",           BSH_PURE },
  { BOP_FILETEST, "identical?",          BSH_PURE },
  { BOP_FILETEST, "owned?",              BSH_PURE },
  { BOP_FILETEST, "pipe?",               BSH_PURE },
  { BOP_FILETEST, "readable?",           BSH_PURE },
  { BOP_FILETEST, "readable_real?",      BSH_PURE },
  { BOP_FILETEST, "setgid?",             BSH_PURE },
  { BOP_FILETEST, "setuid?",             BSH_PURE },
  { BOP_FILETEST, "size",                BSH_PURE },
  { BOP_FILETEST, "size?",               BSH_PURE },
  { BOP_FILETEST, "socket?",             BSH_PURE },
  { BOP_FILETEST, "sticky?",             BSH_PURE },
  { BOP_FILETEST, "symlink?",            BSH_PURE },
  { BOP_FILETEST, "world_readable?",     BSH_PURE },
  { BOP_FILETEST, "world_writable?",     BSH_PURE },
  { BOP_FILETEST, "writable?",           BSH_PURE },
  { BOP_FILETEST, "writable_real?",      BSH_PURE },
  { BOP_FILETEST, "zero?",               BSH_PURE },

  /* ENV answers a new String for each read, and keeps a copy of what it
     is handed (fetch answers its default when the name is unset).
     Stores answer their value argument; delete's missing-key block has
     fetch's argument and result flow. ENV has no retained elements. */
  { BOP_ENV,        "[]",          BSH_PURE },
  { BOP_ENV,        "[]=",         BSH_LAST },
  { BOP_ENV,        "store",       BSH_LAST },
  { BOP_ENV,        "fetch",       BSH_FETCH },
  { BOP_ENV,        "key?",        BSH_PURE },
  { BOP_ENV,        "include?",    BSH_PURE },
  { BOP_ENV,        "delete",      BSH_FETCH },

  /* a proc's, a lambda's or a Method's invocations */
  { BOP_CALLABLE, "call",        BSH_CALL },
  { BOP_CALLABLE, "()",          BSH_CALL },
  { BOP_CALLABLE, "[]",          BSH_CALL },
  { BOP_CALLABLE, "yield",       BSH_CALL },
  { BOP_CALLABLE, "===",         BSH_CALL },

  /* A hand row that wins over its iterator row: catch's block is handed
     its tag and the call answers the block's value (or a throw's), a
     shape no BSH_ITER_* answer has, so the row derives none. Read as
     fresh, the analysis never names the tag or the answer (#6765).
     FETCH records the tag and block result; lexical throw matching
     continues to supply the non-local result. */
  { BOP_KERNEL, "catch",    BSH_FETCH },
  /* CRuby identity observations replace open-ended keeps-nothing defaults.
     Mixed routes use the existing unknown-call treatment until a precise
     share kind can describe every argument and block form. */
  { TY_STRING, "[]=", BSH_LAST },
  { TY_STRING, "append_as_bytes", BSH_RECV },
  { TY_STRING, "bytesplice", BSH_RECV },
  { TY_STRING, "partition", BSH_ARRAY_OF },
  { TY_STRING, "rpartition", BSH_ARRAY_OF },
  { TY_STRING, "each_line", BSH_LINE },
  { TY_STRING, "lines", BSH_LINE },
  { TY_STRING, "gsub", BSH_SUBST },
  { TY_STRING, "gsub!", BSH_SUBST_BANG },
  { TY_STRING, "sub", BSH_SUBST },
  { TY_STRING, "sub!", BSH_SUBST_BANG },
  { TY_STRING, "match", BSH_BLOCK },
  { TY_STRING, "clear", BSH_RECV },
  { TY_STRING, "capitalize", BSH_EMPTY_SELF },
  { TY_STRING, "to_s", BSH_RECV },
  { TY_STRING, "to_str", BSH_RECV },
  { TY_STRING, "force_encoding", BSH_RECV },
  { TY_SYMBOL, "match", BSH_BLOCK },
  { TY_REGEX, "match", BSH_BLOCK },
  { BOP_ANY_ARRAY, "cycle", BSH_QUERY },
  { BOP_ANY_ARRAY, "group_by", BSH_UNKNOWN },
  { BOP_ANY_HASH, "group_by", BSH_UNKNOWN },
  { BOP_ANY_HASH, "transform_keys", BSH_MERGE },
  { TY_RANGE, "sum", BSH_SUM },
  { TY_RANGE, "chain", BSH_UNKNOWN },
  { TY_RANGE, "tally", BSH_UNKNOWN },
  { TY_RANGE, "zip", BSH_UNKNOWN },
  { TY_RANGE, "chunk", BSH_UNKNOWN },
  { TY_RANGE, "grep", BSH_UNKNOWN },
  { TY_RANGE, "grep_v", BSH_UNKNOWN },
  { TY_RANGE, "group_by", BSH_UNKNOWN },
  { TY_RANGE, "to_set", BSH_UNKNOWN },
  { TY_IO, "sum", BSH_SUM },
  { TY_IO, "chain", BSH_UNKNOWN },
  { TY_IO, "tally", BSH_UNKNOWN },
  { TY_IO, "zip", BSH_UNKNOWN },
  { TY_IO, "autoclose=", BSH_LAST },
  { TY_IO, "sync=", BSH_LAST },
  { TY_IO, "putc", BSH_LAST },
  { TY_IO, "chunk", BSH_UNKNOWN },
  { TY_IO, "collect", BSH_UNKNOWN },
  { TY_IO, "collect_concat", BSH_UNKNOWN },
  { TY_IO, "each_with_object", BSH_UNKNOWN },
  { TY_IO, "filter_map", BSH_UNKNOWN },
  { TY_IO, "flat_map", BSH_UNKNOWN },
  { TY_IO, "grep", BSH_UNKNOWN },
  { TY_IO, "grep_v", BSH_UNKNOWN },
  { TY_IO, "group_by", BSH_UNKNOWN },
  { TY_IO, "inject", BSH_UNKNOWN },
  { TY_IO, "map", BSH_UNKNOWN },
  { TY_IO, "reduce", BSH_UNKNOWN },
  { TY_IO, "to_h", BSH_UNKNOWN },
  { TY_IO, "to_set", BSH_UNKNOWN },

#include "builtin_share_pure.inc"

};
#define BOP_NSHARE ((int)(sizeof bop_share_rows / sizeof bop_share_rows[0]))

/* ---- What a builtin iterator yields to its block, and answers (#6765) ----

   A row describes the yield and result for one receiver family, name and
   argument range. Each reader selects the rows it can use. bop_share_find
   checks explicit contracts first, then derives a contract from the first
   eligible iterator row for the name. iter_shape_count filters by argument
   count when known. ty_block_yield asks for a forwardable row regardless
   of argument count.

   The IRF_GAP_* flags on the rows record those differences. For example,
   String#scan has a sharing contract even though neither block reader uses
   its row. When extending a reader, change its flag with a regression test. */
_Static_assert(ITER_OP_MAX <= 255, "IterOp fits in unsigned char");

static const IterRow iter_rows[] = {
  { TY_STRING, "bytes", 0, 0, 1, { YS_NUM }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD, .op = ITER_OP_BYTES },
  { TY_STRING, "chars", 0, 0, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD, .op = ITER_OP_CHARS },
  { TY_STRING, "codepoints", 0, 0, 1, { YS_NUM }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD, .op = ITER_OP_CODEPOINTS },
  { TY_STRING, "each_codepoint", 0, 0, 1, { YS_NUM }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD, .op = ITER_OP_EACH_CODEPOINT },
  { TY_STRING, "grapheme_clusters", 0, 0, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD, .op = ITER_OP_GRAPHEME_CLUSTERS },

  { TY_STRING, "each_char",  0, 0, 1, { YS_FRESH }, IA_RECV, 0, .op = ITER_OP_EACH_CHAR },
  { TY_STRING, "each_line",  0, 0, 1, { YS_FRESH }, IA_RECV, 0, .op = ITER_OP_EACH_LINE },
  { TY_STRING, "each_line",  1, 2, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE, .op = ITER_OP_EACH_LINE },
  { TY_STRING, "each_byte",  0, 0, 1, { YS_NUM }, IA_RECV, 0, .op = ITER_OP_EACH_BYTE },
  { TY_STRING, "each_grapheme_cluster", 0, 0, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE, .op = ITER_OP_EACH_GRAPHEME_CLUSTER },
  { TY_STRING, "scan",       1, 1, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD, .op = ITER_OP_SCAN },
  { TY_STRING, "gsub",       1, 1, 1, { YS_FRESH }, IA_FRESH, IRF_GAP_SHAPE },
  { TY_STRING, "sub",        1, 1, 1, { YS_FRESH }, IA_FRESH, IRF_GAP_SHAPE },
  { TY_STRING, "gsub!",      1, 1, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE },
  { TY_STRING, "sub!",       1, 1, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE },
  { TY_STRING, "upto",       1, 2, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE, .op = ITER_OP_UPTO },
  { TY_STRING, "split",      0, 2, 1, { YS_FRESH }, IA_RECV, IRF_GAP_SHAPE, .op = ITER_OP_SPLIT },

  { BOP_ANY_ARRAY, "each",            0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH, ITER_OP_EACH },
  { BOP_ANY_ARRAY, "each_entry",      0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH, ITER_OP_EACH_ENTRY },
  { BOP_ANY_ARRAY, "reverse_each",    0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH, ITER_OP_REVERSE_EACH },
  { BOP_ANY_ARRAY, "each_with_index", 0, 0, 2, { YS_ELEM, YS_INDEX }, IA_RECV, 0, IR_EACH, ITER_OP_EACH_WITH_INDEX },
  { BOP_ANY_ARRAY, "map",             0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_ARRAY, "collect",         0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_ARRAY, "flat_map",        0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_ARRAY, "collect_concat",  0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, IRF_GAP_SHARE, IR_EACH },
  { BOP_ANY_ARRAY, "filter_map",      0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_ARRAY, "map!",            0, 0, 1, { YS_ELEM }, IA_BLOCKVALS_INPLACE, IRF_SHAPE_BOXED, IR_EACH },
  { BOP_ANY_ARRAY, "collect!",        0, 0, 1, { YS_ELEM }, IA_BLOCKVALS_INPLACE, IRF_SHAPE_BOXED, IR_EACH },
  { BOP_ANY_ARRAY, "select",          0, 0, 1, { YS_ELEM }, IA_SOME, 0, IR_EACH },
  { BOP_ANY_ARRAY, "filter",          0, 0, 1, { YS_ELEM }, IA_SOME, 0, IR_EACH },
  { BOP_ANY_ARRAY, "reject",          0, 0, 1, { YS_ELEM }, IA_SOME, 0, IR_EACH },
  { BOP_ANY_ARRAY, "find_all",        0, 0, 1, { YS_ELEM }, IA_SOME, IRF_GAP_SHARE | IRF_GAP_SHAPE, IR_EACH },
  { BOP_ANY_ARRAY, "select!",         0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH },
  { BOP_ANY_ARRAY, "filter!",         0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH },
  { BOP_ANY_ARRAY, "reject!",         0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH, ITER_OP_REJECT_BANG },
  { BOP_ANY_ARRAY, "keep_if",         0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH },
  { BOP_ANY_ARRAY, "delete_if",       0, 0, 1, { YS_ELEM }, IA_RECV, 0, IR_EACH, ITER_OP_DELETE_IF },
  { BOP_ANY_ARRAY, "find",            0, 0, 1, { YS_ELEM }, IA_ONE, 0 },
  { BOP_ANY_ARRAY, "find",            1, 1, 1, { YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "detect",          0, 0, 1, { YS_ELEM }, IA_ONE, 0 },
  { BOP_ANY_ARRAY, "detect",          1, 1, 1, { YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "find_index",      0, 0, 1, { YS_ELEM }, IA_OTHER, 0 },
  { BOP_ANY_ARRAY, "min_by",          0, 0, 1, { YS_ELEM }, IA_ONE, 0, IR_EACH },
  { BOP_ANY_ARRAY, "min_by",          1, 1, 1, { YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "max_by",          0, 0, 1, { YS_ELEM }, IA_ONE, 0, IR_EACH },
  { BOP_ANY_ARRAY, "max_by",          1, 1, 1, { YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "sort_by",         0, 0, 1, { YS_ELEM }, IA_SOME, 0, IR_EACH },
  { BOP_ANY_ARRAY, "sort_by!",        0, 0, 1, { YS_ELEM }, IA_RECV, 0 },
  { BOP_ANY_ARRAY, "group_by",        0, 0, 1, { YS_ELEM }, IA_GROUPS, 0, IR_EACH },
  { BOP_ANY_ARRAY, "partition",       0, 0, 1, { YS_ELEM }, IA_PARTS, 0, IR_EACH },
  { BOP_ANY_ARRAY, "sum",             0, 1, 1, { YS_ELEM }, IA_OTHER, 0, IR_EACH, ITER_OP_SUM },
  { BOP_ANY_ARRAY, "count",           0, 0, 1, { YS_ELEM }, IA_OTHER, 0, IR_EACH, ITER_OP_COUNT },
  { BOP_ANY_ARRAY, "any?",            0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_ANY },
  { BOP_ANY_ARRAY, "all?",            0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_ALL },
  { BOP_ANY_ARRAY, "none?",           0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_NONE_Q },
  { BOP_ANY_ARRAY, "one?",            0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_ONE },
  { BOP_ANY_ARRAY, "take_while",      0, 0, 1, { YS_ELEM }, IA_SOME, 0, .op = ITER_OP_TAKE_WHILE },
  { BOP_ANY_ARRAY, "drop_while",      0, 0, 1, { YS_ELEM }, IA_SOME, 0, .op = ITER_OP_DROP_WHILE },
  { BOP_ANY_ARRAY, "uniq",            0, 0, 1, { YS_ELEM }, IA_SOME, IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "uniq!",           0, 0, 1, { YS_ELEM }, IA_RECV, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "to_h",            0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_PAIRS, IR_EACH, ITER_OP_TO_H },
  { BOP_ANY_ARRAY, "each_slice",      1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_RUN_BOXED | IRF_SHAPE_BOXED, .op = ITER_OP_EACH_SLICE },
  { BOP_ANY_ARRAY, "each_cons",       1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_RUN_BOXED | IRF_SHAPE_BOXED, .op = ITER_OP_EACH_CONS },
  { BOP_ANY_ARRAY, "combination",     1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_FWD | IRF_SHAPE_BOXED, .op = ITER_OP_COMBINATION },
  { BOP_ANY_ARRAY, "permutation",     0, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_FWD | IRF_SHAPE_BOXED, .op = ITER_OP_PERMUTATION },
  { BOP_ANY_ARRAY, "repeated_combination", 1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_FWD | IRF_SHAPE_BOXED, .op = ITER_OP_REPEATED_COMBINATION },
  { BOP_ANY_ARRAY, "repeated_permutation", 1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_FWD | IRF_SHAPE_BOXED, .op = ITER_OP_REPEATED_PERMUTATION },
  { BOP_ANY_ARRAY, "product",         0, BOP_ARGC_ANY, 1, { YS_TUPLE }, IA_RECV, IRF_GAP_FWD | IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "zip",             1, 1, 1, { YS_TUPLE }, IA_OTHER, IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "zip",             0, 0, 1, { YS_TUPLE }, IA_OTHER, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "zip",             2, BOP_ARGC_ANY, 1, { YS_TUPLE }, IA_OTHER, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "inject",          1, 1, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_FWD | IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "inject",          0, 0, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD | IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "reduce",          1, 1, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_FWD | IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "reduce",          0, 0, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD | IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "each_with_object", 1, 1, 2, { YS_ELEM, YS_MEMO }, IA_MEMO, IRF_GAP_FWD, IR_EACH },
  { BOP_ANY_ARRAY, "each_index",      0, 0, 1, { YS_INDEX }, IA_RECV, IRF_SHAPE_BOXED, IR_EACH },
  { BOP_ANY_ARRAY, "fill",            0, 2, 1, { YS_INDEX }, IA_BLOCKVALS_INPLACE, IRF_SHAPE_BOXED },
  { BOP_ANY_ARRAY, "cycle",           0, 1, 1, { YS_ELEM }, IA_OTHER, IRF_GAP_SHAPE | IRF_GAP_FWD, IR_MANY },
  { BOP_ANY_ARRAY, "min",             0, 0, 2, { YS_ELEM, YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "min",             1, 1, 2, { YS_ELEM, YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "max",             0, 0, 2, { YS_ELEM, YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "max",             1, 1, 2, { YS_ELEM, YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "minmax",          0, 0, 2, { YS_ELEM, YS_ELEM }, IA_PARTS, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "bsearch",         0, 0, 1, { YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "bsearch_index",   0, 0, 1, { YS_ELEM }, IA_OTHER, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "sort",            0, 0, 2, { YS_ELEM, YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "sort!",           0, 0, 2, { YS_ELEM, YS_ELEM }, IA_RECV, IRF_GAP_SHAPE },
  { BOP_ANY_ARRAY, "slice_when",      0, 0, 2, { YS_ELEM, YS_ELEM }, IA_PARTS, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "chunk_while",     0, 0, 2, { YS_ELEM, YS_ELEM }, IA_PARTS, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "slice_before",    0, 0, 1, { YS_ELEM }, IA_PARTS, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "slice_after",     0, 0, 1, { YS_ELEM }, IA_PARTS, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "grep",            1, 1, 1, { YS_ELEM }, IA_BLOCKVALS, IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "grep_v",          1, 1, 1, { YS_ELEM }, IA_BLOCKVALS, IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "rfind",           0, 1, 1, { YS_ELEM }, IA_ONE,       IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "minmax_by",       0, 0, 1, { YS_ELEM }, IA_PARTS,     IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "index",           0, 0, 1, { YS_ELEM }, IA_OTHER,     IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "rindex",          0, 0, 1, { YS_ELEM }, IA_OTHER,     IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_ARRAY, "chunk",           0, 0, 1, { YS_ELEM }, IA_PARTS,     IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD },

  { BOP_ANY_HASH, "each",             0, 0, 1, { YS_PAIR }, IA_RECV, 0, IR_EACH, ITER_OP_EACH },
  { BOP_ANY_HASH, "each_pair",        0, 0, 1, { YS_PAIR }, IA_RECV, 0, IR_EACH, ITER_OP_EACH_PAIR },
  { BOP_ANY_HASH, "each_key",         0, 0, 1, { YS_PAIR_KEY }, IA_RECV, IRF_SHAPE_BOXED, .op = ITER_OP_EACH_KEY },
  { BOP_ANY_HASH, "each_value",       0, 0, 1, { YS_PAIR_VAL }, IA_RECV, IRF_SHAPE_BOXED, .op = ITER_OP_EACH_VALUE },
  { BOP_ANY_HASH, "each_with_index",  0, 0, 2, { YS_PAIR, YS_INDEX }, IA_RECV, IRF_GAP_FWD, IR_EACH, ITER_OP_EACH_WITH_INDEX },
  { BOP_ANY_HASH, "each_entry",       0, 0, 1, { YS_PAIR }, IA_RECV, IRF_GAP_SHARE, IR_EACH, ITER_OP_EACH_ENTRY },
  { BOP_ANY_HASH, "reverse_each",     0, 0, 1, { YS_PAIR }, IA_RECV, IRF_GAP_SHARE | IRF_GAP_SHAPE, IR_EACH, ITER_OP_REVERSE_EACH },
  { BOP_ANY_HASH, "map",              0, 0, 1, { YS_PAIR }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_HASH, "collect",          0, 0, 1, { YS_PAIR }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_HASH, "flat_map",         0, 0, 1, { YS_PAIR }, IA_BLOCKVALS, 0, IR_EACH },
  { BOP_ANY_HASH, "collect_concat",   0, 0, 1, { YS_PAIR }, IA_BLOCKVALS, IRF_GAP_SHARE },
  { BOP_ANY_HASH, "filter_map",       0, 0, 1, { YS_PAIR }, IA_BLOCKVALS, 0 },
  { BOP_ANY_HASH, "select",           0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_SOME, 0 },
  { BOP_ANY_HASH, "filter",           0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_SOME, 0 },
  { BOP_ANY_HASH, "reject",           0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_SOME, 0 },
  { BOP_ANY_HASH, "find_all",         0, 0, 1, { YS_PAIR }, IA_SOME, IRF_GAP_SHARE | IRF_GAP_SHAPE },
  { BOP_ANY_HASH, "select!",          0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_RECV, 0 },
  { BOP_ANY_HASH, "filter!",          0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_RECV, IRF_GAP_SHARE },
  { BOP_ANY_HASH, "reject!",          0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_RECV, 0, .op = ITER_OP_REJECT_BANG },
  { BOP_ANY_HASH, "keep_if",          0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_RECV, 0 },
  { BOP_ANY_HASH, "delete_if",        0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_RECV, 0, .op = ITER_OP_DELETE_IF },
  { BOP_ANY_HASH, "find",             0, 0, 1, { YS_PAIR }, IA_ONE, 0 },
  { BOP_ANY_HASH, "find",             1, 1, 1, { YS_PAIR }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_HASH, "detect",           0, 0, 1, { YS_PAIR }, IA_ONE, 0 },
  { BOP_ANY_HASH, "detect",           1, 1, 1, { YS_PAIR }, IA_ONE, IRF_GAP_SHAPE },
  { BOP_ANY_HASH, "find_index",       0, 0, 1, { YS_PAIR }, IA_OTHER, IRF_GAP_SHARE },
  { BOP_ANY_HASH, "min_by",           0, 0, 1, { YS_PAIR }, IA_ONE, 0 },
  { BOP_ANY_HASH, "min_by",           1, 1, 1, { YS_PAIR }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_HASH, "max_by",           0, 0, 1, { YS_PAIR }, IA_ONE, 0 },
  { BOP_ANY_HASH, "max_by",           1, 1, 1, { YS_PAIR }, IA_SOME, IRF_GAP_SHAPE },
  { BOP_ANY_HASH, "sort_by",          0, 0, 1, { YS_PAIR }, IA_SOME, 0 },
  { BOP_ANY_HASH, "group_by",         0, 0, 1, { YS_PAIR }, IA_GROUPS, 0 },
  { BOP_ANY_HASH, "partition",        0, 0, 1, { YS_PAIR }, IA_PARTS, 0 },
  { BOP_ANY_HASH, "sum",              0, 0, 1, { YS_PAIR }, IA_OTHER, 0, .op = ITER_OP_SUM },
  { BOP_ANY_HASH, "sum",              1, 1, 1, { YS_PAIR }, IA_OTHER, IRF_GAP_SHAPE, .op = ITER_OP_SUM },
  { BOP_ANY_HASH, "count",            0, 0, 1, { YS_PAIR }, IA_OTHER, 0, .op = ITER_OP_COUNT },
  { BOP_ANY_HASH, "any?",             0, 0, 1, { YS_PAIR }, IA_OTHER, 0, .op = ITER_OP_ANY },
  { BOP_ANY_HASH, "all?",             0, 0, 1, { YS_PAIR }, IA_OTHER, 0, .op = ITER_OP_ALL },
  { BOP_ANY_HASH, "none?",            0, 0, 1, { YS_PAIR }, IA_OTHER, 0, .op = ITER_OP_NONE_Q },
  { BOP_ANY_HASH, "one?",             0, 0, 1, { YS_PAIR }, IA_OTHER, IRF_GAP_SHARE, .op = ITER_OP_ONE },
  { BOP_ANY_HASH, "take_while",       0, 0, 1, { YS_PAIR }, IA_SOME, IRF_GAP_SHARE, .op = ITER_OP_TAKE_WHILE },
  { BOP_ANY_HASH, "drop_while",       0, 0, 1, { YS_PAIR }, IA_SOME, IRF_GAP_SHARE, .op = ITER_OP_DROP_WHILE },
  { BOP_ANY_HASH, "to_h",             0, 0, 2, { YS_PAIR_KEY, YS_PAIR_VAL }, IA_BLOCKVALS, IRF_PAIRS, .op = ITER_OP_TO_H },
  { BOP_ANY_HASH, "each_slice",       1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_SHARE | IRF_GAP_SHAPE, .op = ITER_OP_EACH_SLICE },
  { BOP_ANY_HASH, "each_cons",        1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_SHARE | IRF_GAP_SHAPE, .op = ITER_OP_EACH_CONS },
  { BOP_ANY_HASH, "transform_values", 0, 0, 1, { YS_PAIR_VAL }, IA_BLOCKVALS, IRF_GAP_FWD },
  { BOP_ANY_HASH, "transform_values!", 0, 0, 1, { YS_PAIR_VAL }, IA_BLOCKVALS_INPLACE, IRF_GAP_FWD },
  { BOP_ANY_HASH, "transform_keys",   0, 0, 1, { YS_PAIR_KEY }, IA_BLOCKVALS, IRF_GAP_FWD },
  { BOP_ANY_HASH, "transform_keys!",  0, 0, 1, { YS_PAIR_KEY }, IA_BLOCKVALS_INPLACE, IRF_GAP_SHARE | IRF_GAP_FWD },
  { BOP_ANY_HASH, "inject",           0, 1, 2, { YS_MEMO, YS_PAIR }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_HASH, "reduce",           0, 1, 2, { YS_MEMO, YS_PAIR }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_HASH, "each_with_object", 1, 1, 2, { YS_PAIR, YS_MEMO }, IA_MEMO, IRF_GAP_FWD },

  /* an Integer range's elements are Integers */
  { TY_RANGE, "each",             0, 0, 1, { YS_ELEM }, IA_RECV, 0, .op = ITER_OP_EACH },
  { TY_RANGE, "each_entry",       0, 0, 1, { YS_ELEM }, IA_RECV, 0, .op = ITER_OP_EACH_ENTRY },
  { TY_RANGE, "reverse_each",     0, 0, 1, { YS_ELEM }, IA_RECV, IRF_GAP_SHAPE, .op = ITER_OP_REVERSE_EACH },
  { TY_RANGE, "each_with_index",  0, 0, 2, { YS_ELEM, YS_INDEX }, IA_RECV, 0, .op = ITER_OP_EACH_WITH_INDEX },
  { TY_RANGE, "map",              0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0 },
  { TY_RANGE, "collect",          0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0 },
  { TY_RANGE, "flat_map",         0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0 },
  { TY_RANGE, "collect_concat",   0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0 },
  { TY_RANGE, "filter_map",       0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, 0 },
  { TY_RANGE, "select",           0, 0, 1, { YS_ELEM }, IA_SOME, 0 },
  { TY_RANGE, "filter",           0, 0, 1, { YS_ELEM }, IA_SOME, 0 },
  { TY_RANGE, "reject",           0, 0, 1, { YS_ELEM }, IA_SOME, 0 },
  { TY_RANGE, "find_all",         0, 0, 1, { YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { TY_RANGE, "find",             0, 0, 1, { YS_ELEM }, IA_ONE, 0 },
  { TY_RANGE, "find",             1, 1, 1, { YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { TY_RANGE, "detect",           0, 0, 1, { YS_ELEM }, IA_ONE, 0 },
  { TY_RANGE, "detect",           1, 1, 1, { YS_ELEM }, IA_ONE, IRF_GAP_SHAPE },
  { TY_RANGE, "find_index",       0, 0, 1, { YS_ELEM }, IA_OTHER, 0 },
  { TY_RANGE, "min_by",           0, 0, 1, { YS_ELEM }, IA_ONE, 0 },
  { TY_RANGE, "min_by",           1, 1, 1, { YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { TY_RANGE, "max_by",           0, 0, 1, { YS_ELEM }, IA_ONE, 0 },
  { TY_RANGE, "max_by",           1, 1, 1, { YS_ELEM }, IA_SOME, IRF_GAP_SHAPE },
  { TY_RANGE, "sort_by",          0, 0, 1, { YS_ELEM }, IA_SOME, 0 },
  { TY_RANGE, "group_by",         0, 0, 1, { YS_ELEM }, IA_GROUPS, 0 },
  { TY_RANGE, "partition",        0, 0, 1, { YS_ELEM }, IA_PARTS, 0 },
  { TY_RANGE, "sum",              0, 1, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_SUM },
  { TY_RANGE, "count",            0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_COUNT },
  { TY_RANGE, "any?",             0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_ANY },
  { TY_RANGE, "all?",             0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_ALL },
  { TY_RANGE, "none?",            0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_NONE_Q },
  { TY_RANGE, "one?",             0, 0, 1, { YS_ELEM }, IA_OTHER, 0, .op = ITER_OP_ONE },
  { TY_RANGE, "take_while",       0, 0, 1, { YS_ELEM }, IA_SOME, 0, .op = ITER_OP_TAKE_WHILE },
  { TY_RANGE, "drop_while",       0, 0, 1, { YS_ELEM }, IA_SOME, 0, .op = ITER_OP_DROP_WHILE },
  { TY_RANGE, "to_h",             0, 0, 1, { YS_ELEM }, IA_BLOCKVALS, IRF_GAP_SHAPE | IRF_PAIRS, .op = ITER_OP_TO_H },
  { TY_RANGE, "each_slice",       1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_RUN_BOXED, .op = ITER_OP_EACH_SLICE },
  { TY_RANGE, "each_cons",        1, 1, 1, { YS_SUB }, IA_RECV, IRF_GAP_RUN_BOXED, .op = ITER_OP_EACH_CONS },
  { TY_RANGE, "inject",           1, 1, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_FWD },
  { TY_RANGE, "inject",           0, 0, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { TY_RANGE, "reduce",           1, 1, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_FWD },
  { TY_RANGE, "reduce",           0, 0, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { TY_RANGE, "each_with_object", 1, 1, 2, { YS_ELEM, YS_MEMO }, IA_MEMO, IRF_GAP_FWD },
  { TY_RANGE, "step",             0, 1, 1, { YS_NUM }, IA_RECV, IRF_GAP_FWD, .op = ITER_OP_STEP },
  { TY_FLOAT_RANGE, "step",       0, 1, 1, { YS_NUM }, IA_RECV, 0, .op = ITER_OP_STEP },
  { TY_TIME_RANGE, "step",        1, 1, 1, { YS_NUM }, IA_RECV, 0, .op = ITER_OP_STEP },
  { TY_OBJ_RANGE, "each",         0, 0, 1, { YS_ELEM }, IA_RECV, 0, .op = ITER_OP_EACH },
  { TY_OBJ_RANGE, "step",         1, 1, 1, { YS_ELEM }, IA_RECV, 0, .op = ITER_OP_STEP },

  { TY_INT, "times",   0, 0, 1, { YS_NUM }, IA_RECV, 0, IR_COUNT_RECV, ITER_OP_TIMES },
  { TY_INT, "upto",    1, 1, 1, { YS_NUM }, IA_RECV, 0, .op = ITER_OP_UPTO },
  { TY_INT, "downto",  1, 1, 1, { YS_NUM }, IA_RECV, 0, .op = ITER_OP_DOWNTO },
  { TY_INT, "step",    1, 2, 1, { YS_NUM }, IA_RECV, IRF_GAP_FWD, .op = ITER_OP_STEP },
  { TY_FLOAT, "step",  1, 2, 1, { YS_NUM }, IA_RECV, 0, .op = ITER_OP_STEP },

  { BOP_KERNEL, "loop",  0, 0, 0, { YS_NONE }, IA_OTHER, 0, IR_MANY },
  /* a catch's block is handed its tag: the one given, or a fresh Object */
  { BOP_KERNEL, "catch", 0, 1, 1, { YS_ARG0 }, IA_BLOCKVAL, 0, IR_ONCE },

  { BOP_ANY_RECV, "tap",        0, 0, 1, { YS_RECV }, IA_RECV, 0, IR_ONCE, ITER_OP_TAP },
  { BOP_ANY_RECV, "then",       0, 0, 1, { YS_RECV }, IA_BLOCKVAL, 0, IR_ONCE },
  { BOP_ANY_RECV, "yield_self", 0, 0, 1, { YS_RECV }, IA_BLOCKVAL, 0, IR_ONCE },
  /* Enumerable's, read by the shape desugar on any receiver */
  { BOP_ANY_RECV, "each_with_index",  0, 0, 2, { YS_ELEM, YS_INDEX }, IA_RECV, IRF_GAP_SHARE, IR_EACH, ITER_OP_EACH_WITH_INDEX },
  { BOP_ANY_RECV, "each_with_object", 1, 1, 2, { YS_ELEM, YS_MEMO }, IA_MEMO, 0 },
  { BOP_ANY_RECV, "inject", 1, 1, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_RECV, "inject", 0, 0, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_RECV, "reduce", 1, 1, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
  { BOP_ANY_RECV, "reduce", 0, 0, 2, { YS_MEMO, YS_ELEM }, IA_MEMO, IRF_GAP_SHAPE | IRF_GAP_FWD },
};
#define ITER_NROWS ((int)(sizeof iter_rows / sizeof iter_rows[0]))

/* A hash over (family, name) of the share rows and then the iterator rows
   (entry BOP_NSHARE + i), built on first use: the analysis asks for every
   call node, every round of the fixpoint it runs in. A chain lists its
   entries in table order, the share rows first. */
enum { BOP_SHARE_BUCKETS = 2048 };
static int bop_share_head[BOP_SHARE_BUCKETS], bop_share_next[BOP_NSHARE + ITER_NROWS];
static int bop_share_built;
static unsigned bop_share_hash(TyKind fam, const char *name) {
  return (sp_strhash(name) ^ ((unsigned)fam * 2654435761u)) & (BOP_SHARE_BUCKETS - 1);
}
static const char *bop_share_entry(int i, TyKind *fam) {
  if (i < BOP_NSHARE) { *fam = bop_share_rows[i].fam; return bop_share_rows[i].name; }
  *fam = iter_rows[i - BOP_NSHARE].fam;
  return iter_rows[i - BOP_NSHARE].name;
}
static int bop_share_chain(TyKind fam, const char *name) {
  if (!bop_share_built) {
    for (int b = 0; b < BOP_SHARE_BUCKETS; b++) bop_share_head[b] = -1;
    for (int i = BOP_NSHARE + ITER_NROWS - 1; i >= 0; i--) {
      TyKind f;
      const char *n = bop_share_entry(i, &f);
      unsigned b = bop_share_hash(f, n);
      bop_share_next[i] = bop_share_head[b];
      bop_share_head[b] = i;
    }
    bop_share_built = 1;
  }
  return bop_share_head[bop_share_hash(fam, name)];
}

const IterRow *iter_row(TyKind fam, const char *name, int argc, unsigned skip) {
  if (!name) return NULL;
  for (int i = bop_share_chain(fam, name); i >= 0; i = bop_share_next[i]) {
    if (i < BOP_NSHARE) continue;
    const IterRow *r = &iter_rows[i - BOP_NSHARE];
    if (r->fam != fam || (r->flags & skip) || !sp_streq(r->name, name)) continue;
    if (argc >= 0 && (argc < r->argc_min || argc > r->argc_max)) continue;
    return r;
  }
  return NULL;
}

int iter_row_pairs(TyKind fam, const char *name) {
  const IterRow *r = iter_row(fam, name, -1, 0);
  return r && (r->flags & IRF_PAIRS);
}

int object_iter_runs_now(const char *name) {
  return builtin_object_method_known(name) && iter_row(BOP_ANY_RECV, name, -1, 0) && !is_deferred_block_call(NULL, name);
}

IterRuns iter_row_runs(TyKind rt, const char *name, int argc) {
  const IterRow *r = iter_row_of(rt, name, argc);
  if (!r) return IR_MANY;
  if (r->runs != IR_ELEMS) return (IterRuns)r->runs;
  /* every value a step yields is one element's, and no two are: a step per element */
  int elems = 0;
  for (int k = 0; k < r->nyield; k++) {
    if (r->yield[k] == YS_INDEX) continue;
    if (r->yield[k] != YS_ELEM && r->yield[k] != YS_PAIR && r->yield[k] != YS_PAIR_KEY && r->yield[k] != YS_PAIR_VAL) return IR_MANY;
    elems++;
  }
  return elems == 1 ? IR_ELEMS : IR_MANY;
}

#define ITER_NAME_CAP 512
_Static_assert(ITER_NROWS * 2 <= ITER_NAME_CAP, "iter_name_ht load factor <= 50%");
static const char *iter_name_ht[ITER_NAME_CAP];
static unsigned char iter_name_op[ITER_NAME_CAP];
static int iter_name_built;

static void iter_name_ensure(void) {
  if (iter_name_built) return;
  for (int i = 0; i < ITER_NROWS; i++) {
    unsigned h = sp_strhash(iter_rows[i].name) & (ITER_NAME_CAP - 1);
    while (iter_name_ht[h] && !sp_streq(iter_name_ht[h], iter_rows[i].name))
      h = (h + 1) & (ITER_NAME_CAP - 1);
    iter_name_ht[h] = iter_rows[i].name;
    iter_name_op[h] = iter_rows[i].op;
  }
  iter_name_built = 1;
}

int iter_row_named(const char *name) {
  if (!name) return 0;
  iter_name_ensure();
  unsigned h = sp_strhash(name) & (ITER_NAME_CAP - 1);
  while (iter_name_ht[h]) {
    if (sp_streq(iter_name_ht[h], name)) return 1;
    h = (h + 1) & (ITER_NAME_CAP - 1);
  }
  return 0;
}

IterOp iter_op_of_name(const char *name) {
  if (!name) return ITER_OP_NONE;
  iter_name_ensure();
  unsigned h = sp_strhash(name) & (ITER_NAME_CAP - 1);
  while (iter_name_ht[h]) {
    if (sp_streq(iter_name_ht[h], name)) return (IterOp)iter_name_op[h];
    h = (h + 1) & (ITER_NAME_CAP - 1);
  }
  return ITER_OP_NONE;
}

const IterRow *iter_row_of(TyKind rt, const char *name, int argc) {
  const IterRow *r = iter_row(BOP_ANY_RECV, name, argc, 0);
  if (r || !name) return r;
  TyKind fam = rt == BOP_KERNEL ? BOP_KERNEL
             : rt == BOP_ANY_HASH || ty_is_hash(rt) ? BOP_ANY_HASH
             : rt == BOP_ANY_ARRAY || ty_is_array(rt) || ty_is_obj_array(rt) ? BOP_ANY_ARRAY
             : rt == TY_INT || rt == TY_FLOAT || rt == TY_STRING || rt == TY_RANGE ||
               rt == TY_FLOAT_RANGE ? rt
             : TY_UNKNOWN;
  return fam == TY_UNKNOWN ? NULL : iter_row(fam, name, argc, 0);
}

static const TyKind bop_poly_nil_fams[] = {
  BOP_ANY_ARRAY, BOP_ANY_HASH, TY_STRING, TY_SYMBOL, TY_IO, TY_DIR,
  TY_MATCHDATA, TY_TIME, TY_METHOD, TY_PROC, TY_ENV, TY_STR_RANGE
};
#define BOP_POLY_NFAMS ((int)(sizeof bop_poly_nil_fams / sizeof bop_poly_nil_fams[0]))
#define BOP_POLY_ANY_BIT (1u << BOP_POLY_NFAMS)
#define BOP_PNM_CAP 2048
static const char *bop_pnm_key[BOP_PNM_CAP];
static unsigned short bop_pnm_val[BOP_PNM_CAP];
static int bop_pnm_built;

static int bop_poly_fam_index(TyKind fam) {
  for (int i = 0; i < BOP_POLY_NFAMS; i++)
    if (bop_poly_nil_fams[i] == fam) return i;
  return -1;
}

static void bop_pnm_add(const char *name, unsigned bit) {
  unsigned h = sp_strhash(name) & (BOP_PNM_CAP - 1);
  while (bop_pnm_key[h] && !sp_streq(bop_pnm_key[h], name)) h = (h + 1) & (BOP_PNM_CAP - 1);
  bop_pnm_key[h] = name;
  bop_pnm_val[h] = (unsigned short)(bop_pnm_val[h] | bit);
}

static unsigned bop_poly_nil_mask(const char *name) {
  if (!bop_pnm_built) {
    for (int i = 0; i < BOP_NROWS; i++) {
      int k = bop_poly_fam_index(bop_rows[i].recv);
      if (k >= 0) bop_pnm_add(bop_rows[i].name, 1u << k);
    }
    for (int i = 0; i < ITER_NROWS; i++) {
      if (iter_rows[i].fam == BOP_ANY_RECV) bop_pnm_add(iter_rows[i].name, BOP_POLY_ANY_BIT);
      else {
        int k = bop_poly_fam_index(iter_rows[i].fam);
        if (k >= 0) bop_pnm_add(iter_rows[i].name, 1u << k);
      }
    }
    bop_pnm_built = 1;
  }
  unsigned h = sp_strhash(name) & (BOP_PNM_CAP - 1);
  while (bop_pnm_key[h]) {
    if (sp_streq(bop_pnm_key[h], name)) return bop_pnm_val[h];
    h = (h + 1) & (BOP_PNM_CAP - 1);
  }
  return 0;
}

static TyKind bop_nil_family(TyKind rt) {
  if (rt == TY_ARGF) return TY_IO;
  if (ty_is_array(rt) || ty_is_obj_array(rt)) return BOP_ANY_ARRAY;
  if (ty_is_hash(rt)) return BOP_ANY_HASH;
  return rt;
}

static BopNilKind bop_nil_row(TyKind fam, const char *name, int argc, int has_block,
                              BopArgKind arg_of, const void *ud) {
  if (!ty_is_object(fam) && fam != TY_UNKNOWN) {
    const BuiltinOp *op = bop_find_arg(fam, name, argc, has_block, arg_of, ud);
    if (op) {
      if (op->flags & BOPF_SELF_OR_NIL) return BOPN_SELF_OR_NIL;
      if (op->flags & BOPF_TAKEN_NIL) return BOPN_TAKEN;
      if (op->flags & BOPF_MAY_NIL) {
        const IterRow *ir = has_block ? iter_row(fam, name, argc, 0) : NULL;
        if (ir && ir->answer == IA_SOME) return BOPN_NONE;
        return BOPN_MAY_NIL;
      }
      if (op->result == BOPR_ELEM) return BOPN_ELEM_ONLY;
      return BOPN_NONE;
    }
  }
  if (has_block) {
    const IterRow *ir = iter_row_of(fam, name, argc);
    if (ir) {
      if (ir->answer == IA_ONE) return BOPN_MAY_NIL;
      if (ir->answer == IA_RECV) return BOPN_RECV;
      if (ir->answer != IA_MEMO && ir->answer != IA_BLOCKVAL) return BOPN_NONE;
    }
  }
  return BOPN_UNKNOWN;
}

BopNilKind bop_nil_kind(TyKind rt, const char *name,
                        int argc, int has_block, BopArgKind arg_of, const void *ud) {
  if (!name) return BOPN_UNKNOWN;
  if (rt != BOP_KERNEL && (is_self_copy(name) || is_tap_name(name))) return BOPN_RECV;
  if (rt == TY_SYMBOL && (sp_streq(name, "to_sym") || sp_streq(name, "intern"))) return BOPN_RECV;
  if (rt == BOP_KERNEL)
    return sp_streq(name, "gets") ? BOPN_MAY_NIL : BOPN_UNKNOWN;
  if (rt == TY_POLY) {
    unsigned mask = bop_poly_nil_mask(name);
    if (!mask) return BOPN_UNKNOWN;
    int seen = 0;
    if (has_block && (mask & BOP_POLY_ANY_BIT)) {
      const IterRow *ir = iter_row(BOP_ANY_RECV, name, argc, 0);
      if (ir && ir->answer != IA_MEMO && ir->answer != IA_BLOCKVAL) seen = 1;
    }
    for (int i = 0; i < BOP_POLY_NFAMS; i++) {
      if (!(mask & (1u << i))) continue;
      BopNilKind k = bop_nil_row(bop_poly_nil_fams[i], name, argc, has_block, arg_of, ud);
      if (k == BOPN_SELF_OR_NIL) return BOPN_SELF_OR_NIL;
      if (k == BOPN_MAY_NIL || k == BOPN_TAKEN) return BOPN_MAY_NIL;
      if (k != BOPN_UNKNOWN) seen = 1;
    }
    return seen ? BOPN_NONE : BOPN_UNKNOWN;
  }
  return bop_nil_row(bop_nil_family(rt), name, argc, has_block, arg_of, ud);
}

BopElemNil bop_elem_nil_kind(TyKind rt, const char *name, int argc, int has_block,
                             BopArgKind arg_of, const void *ud) {
  if (!name) return BOPEL_NONE;
  TyKind fam = bop_nil_family(rt);
  if (fam != BOP_ANY_ARRAY) {
    if (!ty_is_object(fam) && fam != TY_UNKNOWN) {
      const BuiltinOp *op = bop_find_arg(fam, name, argc, has_block, arg_of, ud);
      if (op && (op->flags & BOPF_ELEM_NIL)) return BOPEL_MAY_NIL;
    }
    return BOPEL_NONE;
  }
  if (has_block && is_map_alias(name)) return BOPEL_MAP;
  if (has_block && (sp_streq(name, "flat_map") || sp_streq(name, "collect_concat")))
    return BOPEL_FLAT_MAP;
  if (has_block && (sp_streq(name, "grep") || sp_streq(name, "grep_v")))
    return BOPEL_MAP;
  if (is_plus_op(name) || (is_union_alias(name) && argc >= 1)) return BOPEL_MERGE;
  if (is_mul_op(name) && argc == 1) {
    TyKind a0 = arg_of ? arg_of(ud, 0) : TY_UNKNOWN;
    return a0 == TY_STRING ? BOPEL_NONE : BOPEL_RECV;
  }
  const BuiltinOp *op = bop_find_arg(BOP_ANY_ARRAY, name, argc, has_block, arg_of, ud);
  if (op) {
    if (op->flags & BOPF_ELEM_NIL) return BOPEL_MAY_NIL;
    if (op->flags & BOPF_KEEP_ELEMS) return BOPEL_RECV;
  }
  if (has_block) {
    const IterRow *ir = iter_row_of(BOP_ANY_ARRAY, name, argc);
    if (ir && (ir->answer == IA_SOME || ir->answer == IA_RECV)) return BOPEL_RECV;
  }
  return BOPEL_NONE;
}

int bop_runtime_callback(const char *name) {
  if (!name) return 0;
  if (bop_callback_roles(name) & (BCR_ASKED | BCR_LOADED | BCR_HOOK)) return 1;
  return is_equality_name(name) || sp_streq(name, "!=") || is_case_eq(name) ||
         is_spaceship_name(name) || is_definition_hook_name(name) ||
         (is_initialize_hook_name(name) && !is_initialize_name(name)) ||
         sp_streq(name, "coerce");
}

/* Whether no value a step yields is one the receiver holds: a new String,
   a number, an index, or a Hash's key (the frozen copy it made). */
static int iter_yields_fresh(const IterRow *r) {
  for (int k = 0; k < r->nyield; k++)
    if (r->yield[k] != YS_FRESH && r->yield[k] != YS_NUM && r->yield[k] != YS_INDEX &&
        r->yield[k] != YS_PAIR_KEY) return 0;
  return 1;
}

/* The BSH_ITER_* (or BSH_PURE) answer of an iterator row. */
static int iter_row_share(const IterRow *r) {
  switch (r->answer) {
  case IA_BLOCKVALS: return BSH_ITER_MAP;
  case IA_BLOCKVALS_INPLACE: return BSH_ITER_MAP_BANG;
  case IA_MEMO: return r->yield[0] == YS_MEMO ? BSH_ITER_MEMO0 : BSH_ITER_MEMO1;
  case IA_GROUPS: case IA_PARTS: return BSH_ITER_SUB;
  default: break;
  }
  for (int k = 0; k < r->nyield; k++)
    if (r->yield[k] == YS_SUB || r->yield[k] == YS_TUPLE) return BSH_ITER_SUB;
  if (r->nyield >= 1 && r->yield[0] == YS_RECV)
    return r->answer == IA_RECV ? BSH_ITER_SELF : r->answer == IA_BLOCKVAL ? BSH_ITER_THEN : 0;
  if (iter_yields_fresh(r)) return r->answer == IA_RECV ? BSH_ITER_FRESH_RECV : BSH_ITER_FRESH;
  switch (r->answer) {
  case IA_RECV:  return BSH_ITER;
  case IA_SOME:  return BSH_ITER_SEL;
  case IA_ONE:   return BSH_ITER_FIND;
  case IA_OTHER: return BSH_PURE;
  default:       return 0;
  }
}


/* Even a numeric iterator can carry a String in its memo or block result. */
static int iter_share_family(TyKind fam) {
  return fam == TY_STRING || fam == BOP_ANY_ARRAY || fam == BOP_ANY_HASH || fam == BOP_KERNEL ||
         fam == BOP_ANY_RECV || fam == TY_RANGE || fam == TY_FLOAT_RANGE || fam == TY_INT || fam == TY_FLOAT;
}

/* Check a hand-written contract against the same first eligible row
   bop_share_find would use in its absence. */
static int iter_share(TyKind fam, const char *name) {
  if (!iter_share_family(fam)) return 0;
  const IterRow *r = iter_row(fam, name, -1, IRF_GAP_SHARE);
  return r ? iter_row_share(r) : 0;
}

/* a name's hand row, else its iterator row's answer (one chain walk: hand rows precede iterator rows) */
static int bop_share_find(TyKind fam, const char *name) {
  int iter_ok = iter_share_family(fam);
  for (int i = bop_share_chain(fam, name); i >= 0; i = bop_share_next[i]) {
    if (i < BOP_NSHARE) {
      if (bop_share_rows[i].fam == fam && sp_streq(bop_share_rows[i].name, name))
        return bop_share_rows[i].share;
    } else {
      if (!iter_ok) break;
      const IterRow *r = &iter_rows[i - BOP_NSHARE];
      if (r->fam == fam && !(r->flags & IRF_GAP_SHARE) && sp_streq(r->name, name))
        return iter_row_share(r);
    }
  }
  return 0;
}

int bop_share_named(TyKind fam, const char *name) {
  return name ? bop_share_find(fam, name) : 0;
}
/* See builtin_ops.h. */
int bop_kernel_internal(const char *name) {
  for (int i = bop_key_first(BOP_KERNEL, name); i < BOP_NROWS; i++) {
    const BuiltinOp *r = &bop_rows[bop_index[i]];
    if (bop_cmp_key(BOP_KERNEL, name, r) != 0) break;
    if (r->flags & BOPF_INTERNAL) return 1;
  }
  return 0;
}
int bop_share_kinds(const char *name, int *out, int max) {
  static const TyKind fams[] = { BOP_ANY_RECV, TY_STRING, BOP_ANY_ARRAY, BOP_ANY_HASH };
  int n = 0;
  if (!name) return 0;
  for (size_t i = 0; i < sizeof fams / sizeof fams[0] && n < max; i++) {
    int s = bop_share_find(fams[i], name), j = 0;
    /* The rows tell what a String's identity does: a Hash's key is the
       frozen copy the Hash made, so keys and key answer no String handed
       in (PURE). The key object itself is what a class fact tracks, and
       those answer it: a container of the elements, an element. */
    if (fams[i] == BOP_ANY_HASH && s == BSH_PURE && sp_streq(name, "keys")) s = BSH_SUB;
    if (fams[i] == BOP_ANY_HASH && s == BSH_PURE && sp_streq(name, "key")) s = BSH_ELEM;
    if (!s) continue;
    while (j < n && out[j] != s) j++;
    if (j == n) out[n++] = s;
  }
  /* The rows have no Enumerator family, and an Enumerator hands on what
     the four families' rows do not say: next and peek answer an element
     (String's and Integer's next is the successor, PURE, which alone left
     a user object out of the value's classes: #9620), next_values and
     peek_values an Array of the elements. */
  static const struct { const char *name; int share; } others[] = {
    { "next", BSH_ELEM }, { "peek", BSH_ELEM }, { "next_values", BSH_SUB }, { "peek_values", BSH_SUB },
    { "digits", BSH_PURE },   /* Integer#digits, in no family's rows: a new Array of Integers, not the receiver an unknown name may answer (a boxed receiver's set may hold containers) */
    { NULL, 0 } };
  for (int k = 0; others[k].name && n < max; k++) {
    if (!sp_streq(name, others[k].name)) continue;
    int j = 0;
    while (j < n && out[j] != others[k].share) j++;
    if (j == n) out[n++] = others[k].share;
  }
  return n;
}

/* A family whose builtin methods keep no String they are handed and answer
   none the receiver holds, unless a row says otherwise: the scalars, a
   String (its methods copy their arguments' bytes), and IO (it writes them
   out). An unobserved name there is one the CRuby observations do not
   list: a method of a class they do not cover (Socket's connect), or no
   method at all, which raises NoMethodError and hands nothing on. */
static int bop_share_pure_family(TyKind fam) {
  switch (fam) {
  case TY_STRING: case TY_IO: case TY_INT: case TY_BIGINT: case TY_FLOAT: case TY_SYMBOL:
  case TY_BOOL: case TY_NIL: case TY_RANGE: case TY_FLOAT_RANGE: case TY_TIME: case TY_COMPLEX:
  case TY_RATIONAL: case TY_REGEX: case TY_MATCHDATA: case TY_RANDOM:
    return 1;
  default:
    return 0;
  }
}
/* ...except the reflective names, which run any method, or code, on the
   receiver: what those hand on is unknown */
enum { BOP_REFL_CAP = 64 };
static const char *bop_refl_ht[BOP_REFL_CAP];
static int bop_refl_built;
static int bop_share_reflective(const char *name) {
  if (!bop_refl_built) {
    static const char *const names[] = {
      "send", "__send__", "public_send", "instance_eval", "instance_exec", "extend",
      "instance_variable_get", "instance_variable_set", "remove_instance_variable",
      "method", "public_method", "singleton_method", "define_singleton_method",
      "tap", "then", "yield_self", NULL };
    for (int i = 0; names[i]; i++) {
      unsigned h = sp_strhash(names[i]) & (BOP_REFL_CAP - 1);
      while (bop_refl_ht[h]) h = (h + 1) & (BOP_REFL_CAP - 1);
      bop_refl_ht[h] = names[i];
    }
    bop_refl_built = 1;
  }
  unsigned h = sp_strhash(name) & (BOP_REFL_CAP - 1);
  while (bop_refl_ht[h]) {
    if (sp_streq(bop_refl_ht[h], name)) return 1;
    h = (h + 1) & (BOP_REFL_CAP - 1);
  }
  return 0;
}

int bop_share(TyKind fam, const char *name) {
  if (!name) return 0;
  /* "*" is an operator; the family default is bop_share_pure_family's */
  int s = bop_share_find(fam, name);
  if (!s && bop_share_pure_family(fam) && !bop_share_reflective(name)) s = BSH_PURE;
  return s;
}



TyKind iter_yield_kind(const IterRow *r, int k, TyKind rt) {
  int boxed = rt == TY_POLY;
  switch (k >= 0 && k < r->nyield ? r->yield[k] : YS_NONE) {
  case YS_ELEM:     return boxed || rt == TY_OBJ_RANGE ? TY_POLY : rt == TY_RANGE ? TY_INT : ty_array_elem(rt);
  case YS_PAIR_KEY: return boxed ? TY_POLY : ty_hash_key(rt);
  case YS_PAIR_VAL: return boxed ? TY_POLY : ty_hash_val(rt);
  case YS_SUB:      return boxed || (r->flags & IRF_GAP_RUN_BOXED) ? TY_POLY_ARRAY : rt;
  case YS_TUPLE:    return TY_POLY_ARRAY;
  case YS_FRESH:    return TY_STRING;
  case YS_NUM:      return rt == TY_TIME_RANGE ? TY_TIME : rt == TY_FLOAT || rt == TY_FLOAT_RANGE ? TY_FLOAT : TY_INT;
  case YS_INDEX:    return TY_INT;
  case YS_RECV:     return rt;
  default:          return TY_UNKNOWN;
  }
}

/* The block-shape desugar's family of a receiver kind; a boxed receiver
   reads the Array's IRF_SHAPE_BOXED rows, then the Hash's. */
static const IterRow *iter_shape_row(TyKind rt, const char *nm, int argc) {
  const IterRow *r = iter_row(BOP_ANY_RECV, nm, argc, IRF_GAP_SHAPE);
  if (r) return r;
  if (rt == TY_POLY) {
    r = iter_row(BOP_ANY_ARRAY, nm, argc, IRF_GAP_SHAPE);
    if (!r || !(r->flags & IRF_SHAPE_BOXED)) r = iter_row(BOP_ANY_HASH, nm, argc, IRF_GAP_SHAPE);
    return r && (r->flags & IRF_SHAPE_BOXED) ? r : NULL;
  }
  TyKind fam = ty_is_hash(rt) ? BOP_ANY_HASH
             : ty_is_array(rt) || ty_is_obj_array(rt) ? BOP_ANY_ARRAY
             : rt == TY_INT || rt == TY_FLOAT || rt == TY_STRING || rt == TY_RANGE ||
               rt == TY_FLOAT_RANGE ? rt
             : TY_UNKNOWN;
  return fam == TY_UNKNOWN ? NULL : iter_row(fam, nm, argc, IRF_GAP_SHAPE);
}

int iter_shape_count(TyKind rt, const char *nm, int argc, TyKind *elem, int *hash_pair) {
  *hash_pair = 0;
  *elem = TY_UNKNOWN;
  const IterRow *r = iter_shape_row(rt, nm, argc);
  if (!r || r->nyield == 0) return 0;
  if (r->nyield > 1) return r->nyield;
  if (r->yield[0] == YS_PAIR) { *hash_pair = 1; return 1; }
  /* tap, then and yield_self yield the receiver, whatever it is */
  *elem = iter_yield_kind(r, 0, rt);
  return r->yield[0] == YS_RECV && rt == TY_UNKNOWN ? 0 : 1;
}

/* What is wrong with a row on its face, or NULL. */
static const char *iter_row_malformed(const IterRow *r) {
  if (r->fam != TY_STRING && r->fam != BOP_ANY_ARRAY && r->fam != BOP_ANY_HASH &&
      r->fam != TY_RANGE && r->fam != TY_FLOAT_RANGE && r->fam != TY_TIME_RANGE && r->fam != TY_OBJ_RANGE &&
      !ty_is_int_or_float(r->fam) &&
      r->fam != BOP_KERNEL && r->fam != BOP_ANY_RECV) return "not a row family";
  if (r->argc_min < 0 || r->argc_min > r->argc_max) return "argument counts out of order";
  if (r->nyield > 3) return "more than three values a step";
  int sub = 0;
  for (int k = 0; k < 3; k++) {
    if (k < r->nyield && (r->yield[k] == YS_NONE || r->yield[k] > YS_ARG0)) return "a yielded value with no source";
    if (k >= r->nyield && r->yield[k] != YS_NONE) return "a source past the values a step yields";
    if (r->yield[k] == YS_SUB) sub = 1;
  }
  if (r->answer > IA_OTHER) return "no answer";
  if (r->flags & ~(IRF_GAP_SHARE | IRF_GAP_SHAPE | IRF_GAP_FWD | IRF_GAP_RUN_BOXED | IRF_SHAPE_BOXED | IRF_PAIRS))
    return "an unknown flag";
  if ((r->flags & IRF_GAP_RUN_BOXED) && !sub) return "IRF_GAP_RUN_BOXED on a row yielding no run";
  if (r->runs > IR_MANY || (r->runs == IR_COUNT_RECV && r->fam != TY_INT)) return "a bad run count";
  if ((r->flags & IRF_SHAPE_BOXED) && r->fam != BOP_ANY_ARRAY && r->fam != BOP_ANY_HASH)
    return "IRF_SHAPE_BOXED on a row neither an Array's nor a Hash's";
  if (r->op >= ITER_OP_MAX) return "op out of range";
  return NULL;
}

void iter_rows_check(void) {
  for (int i = 0; i < ITER_NROWS; i++) {
    const IterRow *r = &iter_rows[i];
    const char *why = iter_row_malformed(r);
    /* none of the rows after it of its family and name may take one of
       its argument counts: iter_row would never reach that row there.
       All rows sharing a name must agree on op, and distinct names may not
       share a non-NONE op. */
    for (int j = i + 1; !why && j < ITER_NROWS; j++) {
      const IterRow *o = &iter_rows[j];
      int same_name = sp_streq(o->name, r->name);
      if (o->fam == r->fam && same_name &&
          o->argc_min <= r->argc_max && r->argc_min <= o->argc_max)
        why = "another row of the name takes one of its argument counts";
      else if (same_name && o->op != r->op)
        why = "another row of the name disagrees on op";
      else if (!same_name && r->op != ITER_OP_NONE && o->op == r->op)
        why = "another row with a different name reuses its op";
    }
    if (!why && iter_op_of_name(r->name) != (IterOp)r->op)
      why = "iter_op_of_name disagrees with row op";
    if (why) fprintf(stderr, "plan-check: iter-row-error: %s (family %d, %d..%d): %s\n",
                     r->name, (int)r->fam, r->argc_min, r->argc_max, why);
  }
  /* a hand row with an iterator's answer overrides its row's: one with no
     row to override is no iterator, and one that repeats the derived
     answer is stale. Families not read by iter_share keep independent
     hand rows rather than overriding iterator rows. */
  for (int i = 0; i < BOP_NSHARE; i++) {
    const BopShareRow *h = &bop_share_rows[i];
    if (!iter_share_family(h->fam)) continue;
    if (h->share >= BSH_ITER && h->share <= BSH_ITER_THEN) {
      const char *why = !iter_row(h->fam, h->name, -1, IRF_GAP_SHARE) ? "names no iterator row"
                      : h->share == iter_share(h->fam, h->name) ? "repeats the answer its iterator row derives"
                      : NULL;
      if (why) fprintf(stderr, "plan-check: iter-row-error: %s (family %d): its hand share row %s\n",
                       h->name, (int)h->fam, why);
    } else if (!h->generated && h->share == BSH_PURE && iter_share(h->fam, h->name) == BSH_PURE) {
      fprintf(stderr, "plan-check: iter-row-error: %s (family %d): its hand share row repeats the answer its iterator row derives\n",
              h->name, (int)h->fam);
    }
  }
}

#ifdef SP_BOP_SHARE_CHECK
/* The probe records identity edges, not Ruby value equality. These are the
   conservative projections of sh_builtin's existing share kinds. Receiver
   mutation is a separate fact (bop_name_mutates), not a promise of BSH_PURE.
   An unobserved edge is only an optimisation candidate: finite probing does
   not prove that no other argument shape can take it. */
static void bop_share_effects(int s, int container, int argc, int block, unsigned out[4]) {
  unsigned r = 1, e = 2, a = ((1u << argc) - 1) << 2, b = block ? 32 : 0;
  unsigned last = argc ? 1u << (argc + 1) : 0;
  out[0] = out[1] = out[2] = out[3] = 0;
  switch (s) {
  case BSH_PURE: out[2] = container ? e : 0; break;
  case BSH_FROZEN: out[3] = r; break;
  case BSH_RECV: case BSH_EMPTY_SELF: case BSH_ITER_FRESH_RECV: out[0] = r | e; break;
  case BSH_CLAMP: out[0] = r | e | a; break;
  case BSH_ELEM: case BSH_ELEM_N: case BSH_SUB: case BSH_FLATTEN:
    out[0] = e; break;
  case BSH_FETCH: out[0] = e | (argc >= 2 ? last : 0) | b; out[2] = block && argc ? 4 : 0; break;
  case BSH_SUBST: case BSH_SUBST_BANG:
    out[0] = !block && argc < 2 ? r | e | 4 : s == BSH_SUBST_BANG ? r | e : 0;
    out[2] = block && argc ? 4 : 0;
    break;
  case BSH_LINE: out[0] = r | e; out[2] = argc ? r | e : 0; break;
  case BSH_BLOCK: out[0] = b; break;
  case BSH_LAST: out[0] = last; break;
  case BSH_SUM: out[0] = e | (argc ? 4 : 0) | b; out[2] = e; break;
  case BSH_FILL:
    out[0] = r | e | (block ? b : a); out[1] = block ? b : a; break;
  case BSH_QUERY: out[0] = block ? 0 : r | e; out[2] = e; break;
  case BSH_STORE_LAST: out[0] = last; out[1] = last; break;
  case BSH_STORE_ALL: case BSH_STORE_TAIL:
    out[0] = r | e | a; out[1] = s == BSH_STORE_TAIL ? a & ~4u : a; break;
  case BSH_MERGE: out[0] = r | e | a | b; out[1] = a | b; out[2] = e | a; break;
  case BSH_ARGS: case BSH_ARRAY_OF: out[0] = a; break;
  /* The second argument holds the optional buffer keyword. */
  case BSH_PACK: out[0] = out[3] = argc >= 2 ? 8 : 0; break;
  case BSH_FILL1: out[0] = out[3] = 8; break;
  case BSH_FILL2: out[0] = out[3] = 16; break;
  case BSH_ITER: case BSH_ITER_SEL: case BSH_ITER_FIND: case BSH_ITER_SUB:
    out[0] = r | e; out[2] = e; break;
  case BSH_ITER_MAP: case BSH_ITER_MAP_BANG:
    out[0] = !block || s == BSH_ITER_MAP_BANG ? r | e | b : b; out[2] = e;
    if (s == BSH_ITER_MAP_BANG) out[1] = b;
    break;
  case BSH_ITER_MEMO0: case BSH_ITER_MEMO1:
    out[0] = e | 4 | (s == BSH_ITER_MEMO0 ? b : 0); out[2] = e | 4; break;
  case BSH_ITER_SELF: out[0] = r | e; out[2] = r | e; break;
  case BSH_ITER_THEN: out[0] = block ? b : r | e; out[2] = r | e; break;
  case BSH_ITER_FRESH: break;
  case BSH_IVAR_GET: out[0] = e; break;
  case BSH_IVAR_SET: out[0] = 8; out[1] = 8; break;
  case BSH_EXEC: out[0] = b; out[1] = a; out[2] = a; break;
  case BSH_NEW_FILL: out[0] = (argc ? 4 : 0) | (argc >= 2 ? 8 : 0) | b; break;
  case BSH_NEW_DEFAULT: out[0] = (argc ? 4 : 0) | b; out[2] = b; break;
  case BSH_NEW_FIELDS: out[0] = argc ? 4 : 0; break;
  case BSH_CALL: case BSH_METHOD_REF: case BSH_NEW: case BSH_NEW_YIELDER: case BSH_UNKNOWN:
    out[0] = out[1] = out[2] = out[3] = 63; break;
  default:
    fprintf(stderr, "bop-share-check: share kind %d has no effect contract\n", s);
    exit(1);
  }
  if (!block) out[2] = 0;
}

static const char *bop_share_kind_name(int s) {
  switch (s) {
  case BSH_PURE: return "BSH_PURE";
  case BSH_FROZEN: return "BSH_FROZEN";
  case BSH_RECV: return "BSH_RECV";
  case BSH_CLAMP: return "BSH_CLAMP";
  case BSH_ELEM: return "BSH_ELEM";
  case BSH_SUB: return "BSH_SUB";
  case BSH_STORE_LAST: return "BSH_STORE_LAST";
  case BSH_STORE_ALL: return "BSH_STORE_ALL";
  case BSH_STORE_TAIL: return "BSH_STORE_TAIL";
  case BSH_MERGE: return "BSH_MERGE";
  case BSH_ARGS: return "BSH_ARGS";
  case BSH_ARRAY_OF: return "BSH_ARRAY_OF";
  case BSH_PACK: return "BSH_PACK";
  case BSH_FILL1: return "BSH_FILL1";
  case BSH_FILL2: return "BSH_FILL2";
  case BSH_ITER_THEN: return "BSH_ITER_THEN";
  case BSH_ITER: return "BSH_ITER";
  case BSH_ITER_SEL: return "BSH_ITER_SEL";
  case BSH_ITER_MAP: return "BSH_ITER_MAP";
  case BSH_ITER_MAP_BANG: return "BSH_ITER_MAP_BANG";
  case BSH_ITER_SUB: return "BSH_ITER_SUB";
  case BSH_ITER_FIND: return "BSH_ITER_FIND";
  case BSH_ITER_FRESH: return "BSH_ITER_FRESH";
  case BSH_ITER_FRESH_RECV: return "BSH_ITER_FRESH_RECV";
  case BSH_ITER_MEMO0: return "BSH_ITER_MEMO0";
  case BSH_ITER_MEMO1: return "BSH_ITER_MEMO1";
  case BSH_ITER_SELF: return "BSH_ITER_SELF";
  case BSH_FETCH: return "BSH_FETCH";
  case BSH_ELEM_N: return "BSH_ELEM_N";
  case BSH_CALL: return "BSH_CALL";
  case BSH_METHOD_REF: return "BSH_METHOD_REF";
  case BSH_IVAR_GET: return "BSH_IVAR_GET";
  case BSH_IVAR_SET: return "BSH_IVAR_SET";
  case BSH_EXEC: return "BSH_EXEC";
  case BSH_NEW: return "BSH_NEW";
  case BSH_FLATTEN: return "BSH_FLATTEN";
  case BSH_NEW_FILL: return "BSH_NEW_FILL";
  case BSH_NEW_DEFAULT: return "BSH_NEW_DEFAULT";
  case BSH_NEW_YIELDER: return "BSH_NEW_YIELDER";
  case BSH_NEW_FIELDS: return "BSH_NEW_FIELDS";
  case BSH_LAST: return "BSH_LAST";
  case BSH_SUM: return "BSH_SUM";
  case BSH_FILL: return "BSH_FILL";
  case BSH_QUERY: return "BSH_QUERY";
  case BSH_SUBST: return "BSH_SUBST";
  case BSH_SUBST_BANG: return "BSH_SUBST_BANG";
  case BSH_LINE: return "BSH_LINE";
  case BSH_BLOCK: return "BSH_BLOCK";
  case BSH_EMPTY_SELF: return "BSH_EMPTY_SELF";
  case BSH_UNKNOWN: return "BSH_UNKNOWN";
  default: return "unknown";
  }
}

static int bop_share_spec_one(TyKind fam, const char *cls, const char *name,
                              int argc, int block, int object, unsigned origins, unsigned wrapped,
                              unsigned ret, unsigned store, unsigned yield, unsigned mut,
                              int *more, int *unknown) {
  int s = bop_share_named(fam, name);
  int container = fam == BOP_ANY_ARRAY || fam == BOP_ANY_HASH;
  if (!s) s = bop_share_named(BOP_ANY_RECV, name);
  if (!s && !container) s = bop_share(fam, name);
  if (!s) { (*unknown)++; return 0; }
  unsigned want[4], got[4] = { ret, store, yield, mut };
  bop_share_effects(s, container, argc, block, want);
  if ((object || (wrapped & 4)) && fam == BOP_ANY_HASH && s == BSH_STORE_LAST && argc >= 2) want[1] |= 4;
  /* String identity and mutation also have existing operation-row facts.
     The report keeps mutation separate; only argument mutation belongs to
     the share kind's buffer contract. */
  if (fam == TY_STRING) {
    if (bop_name_mutates(name, 0)) want[3] |= 1;
  }
  unsigned missing = 0, extra = 0;
  for (int k = 0; k < 3; k++) {
    missing |= got[k] & ~want[k];
    extra |= want[k] & origins & ~got[k];
  }
  missing |= (mut & 28) & ~want[3];
  if (extra && !missing) (*more)++;
  if (missing || (extra && getenv("SPINEL_SHARE_CHECK_VERBOSE"))) {
    printf("%s\t%s\t%s\t%s\t%d/%d/%s\t%u/%u/%u/%u\t%u/%u/%u/%u\n",
           missing ? "LESS" : "MORE", cls, name, bop_share_kind_name(s), argc, block, object ? "Object" : "String",
           got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3]);
  }
  return missing != 0;
}

int builtin_ops_share_check(void) {
  static const struct {
    TyKind fam;
    const char *cls, *name;
    unsigned char argc, shapes, base_origins, wrapped, ret, store, yield, mut;
  } specs[] = {
#define BSS(fam, cls, name, argc, shapes, base_origins, wrapped, ret, store, yield, mut) \
    { fam, cls, name, argc, shapes, base_origins, wrapped, ret, store, yield, mut },
#include "builtin_share_spec.inc"
#undef BSS
  };
  int bad = 0, dups = 0, more = 0, unknown = 0, count = 0;
  for (int i = 0; i < BOP_NSHARE; i++) {
    for (int j = i + 1; j < BOP_NSHARE; j++) {
      if (bop_share_rows[i].fam == bop_share_rows[j].fam &&
          sp_streq(bop_share_rows[i].name, bop_share_rows[j].name)) {
        printf("DUP\t%d\t%s\t%s shadows %s\n", (int)bop_share_rows[i].fam, bop_share_rows[i].name,
               bop_share_kind_name(bop_share_rows[i].share), bop_share_kind_name(bop_share_rows[j].share));
        dups++;
      }
    }
  }
  int nrows = (int)(sizeof specs / sizeof specs[0]);
  if (getenv("SPINEL_SHARE_CHECK_VERBOSE")) puts("comparison\tclass\tmethod\tshare-kind\targc/block/marker\tobserved R/S/Y/M\tallowed R/S/Y/M");
  for (int i = 0; i < nrows; i++) {
    for (int sh = 0; sh < 4; sh++) {
      if (!(specs[i].shapes & (1u << sh))) continue;
      int block = (sh >> 1) & 1, object = sh & 1;
      unsigned origins = specs[i].base_origins | (block ? 32u : 0u);
      count++;
      bad += bop_share_spec_one(specs[i].fam, specs[i].cls, specs[i].name,
                               specs[i].argc, block, object, origins, specs[i].wrapped,
                               specs[i].ret, specs[i].store, specs[i].yield, specs[i].mut, &more, &unknown);
    }
  }
  printf("bop-share-check: %d observed shapes, %d less conservative, %d duplicate contracts, %d potential opportunities, %d unknown contracts\n",
         count, bad, dups, more, unknown);
  return bad + dups;
}

#endif

typedef struct {
  const char *name;
  unsigned char argc;
  BopMathOp op;
  const char *c_fn;
  const char *poly_c_fn;
} BopMathEntry;

static const BopMathEntry k_bop_math[] = {
  { "sqrt",   1, BMATH_SQRT,     "sp_math_sqrt",     NULL },
  { "sin",    1, BMATH_SIN,      "sin",              NULL },
  { "cos",    1, BMATH_COS,      "cos",              NULL },
  { "tan",    1, BMATH_TAN,      "tan",              NULL },
  { "asin",   1, BMATH_ASIN,     "sp_math_asin",     NULL },
  { "acos",   1, BMATH_ACOS,     "sp_math_acos",     NULL },
  { "atan",   1, BMATH_ATAN,     "atan",             NULL },
  { "sinh",   1, BMATH_SINH,     "sinh",             NULL },
  { "cosh",   1, BMATH_COSH,     "cosh",             NULL },
  { "tanh",   1, BMATH_TANH,     "tanh",             NULL },
  { "asinh",  1, BMATH_ASINH,    "asinh",            NULL },
  { "acosh",  1, BMATH_ACOSH,    "sp_math_acosh",    NULL },
  { "atanh",  1, BMATH_ATANH,    "sp_math_atanh",    NULL },
  { "exp",    1, BMATH_EXP,      "exp",              NULL },
  { "cbrt",   1, BMATH_CBRT,     "sp_math_cbrt",     NULL },
  { "expm1",  1, BMATH_EXPM1,    "expm1",            NULL },
  { "log1p",  1, BMATH_LOG1P,    "sp_math_log1p",    NULL },
  { "erf",    1, BMATH_ERF,      "erf",              NULL },
  { "erfc",   1, BMATH_ERFC,     "erfc",             NULL },
  { "gamma",  1, BMATH_GAMMA,    "sp_math_gamma",    NULL },
  { "log",    1, BMATH_LOG,      "sp_math_log",      "sp_poly_math_log" },
  { "log2",   1, BMATH_LOG2,     "sp_math_log2",     "sp_poly_math_log2" },
  { "log10",  1, BMATH_LOG10,    "sp_math_log10",    "sp_poly_math_log10" },
  { "atan2",  2, BMATH_ATAN2,    "atan2",            NULL },
  { "hypot",  2, BMATH_HYPOT,    "hypot",            NULL },
  { "log",    2, BMATH_LOG_BASE, "sp_math_log_base", "sp_poly_math_log_base" },
};

BopMathOp bop_math_lookup(const char *name, int argc) {
  if (!name) return BMATH_NONE;
  for (size_t i = 0; i < sizeof(k_bop_math) / sizeof(k_bop_math[0]); i++) {
    if ((argc < 0 || (int)k_bop_math[i].argc == argc) && sp_streq(name, k_bop_math[i].name))
      return k_bop_math[i].op;
  }
  return BMATH_NONE;
}

const char *bop_math_c_fn(BopMathOp op) {
  for (size_t i = 0; i < sizeof(k_bop_math) / sizeof(k_bop_math[0]); i++)
    if (k_bop_math[i].op == op) return k_bop_math[i].c_fn;
  return NULL;
}

const char *bop_math_poly_c_fn(BopMathOp op) {
  for (size_t i = 0; i < sizeof(k_bop_math) / sizeof(k_bop_math[0]); i++)
    if (k_bop_math[i].op == op) return k_bop_math[i].poly_c_fn;
  return NULL;
}

typedef struct {
  const char *name;
  const char *c_expr;
} BopMathConstEntry;

static const BopMathConstEntry k_bop_math_consts[] = {
  { "PI", "SP_FLT_PI" },
  { "E",  "SP_FLT_E"  },
};

const char *bop_math_const_c_expr(const char *name) {
  if (!name) return NULL;
  for (size_t i = 0; i < sizeof(k_bop_math_consts) / sizeof(k_bop_math_consts[0]); i++) {
    if (sp_streq(name, k_bop_math_consts[i].name))
      return k_bop_math_consts[i].c_expr;
  }
  return NULL;
}

/* See builtin_ops.h. */
BopArithOp bop_arith_lookup(TyKind in, TyKind rhs, const char *op) {
  static const struct { const char *op; BopArithOp i, f; } rows[] = {
    { "+",  BARITH_INT_ADD, BARITH_FLOAT_ADD },
    { "-",  BARITH_INT_SUB, BARITH_FLOAT_SUB },
    { "*",  BARITH_INT_MUL, BARITH_FLOAT_MUL },
    { "/",  BARITH_INT_DIV, BARITH_FLOAT_DIV },
    { "%",  BARITH_INT_MOD, BARITH_FLOAT_MOD },
    { "**", BARITH_INT_POW, BARITH_FLOAT_POW },
  };
  if (!op || (in != TY_INT && in != TY_FLOAT)) return BARITH_NONE;
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++) {
    if (!sp_streq(rows[i].op, op)) continue;
    BopArithOp a = in == TY_INT ? rows[i].i : rows[i].f;
    return a == BARITH_FLOAT_MOD && rhs == TY_INT ? BARITH_FLOAT_MOD_INT : a;
  }
  return BARITH_NONE;
}

/* See builtin_ops.h. */
const char *bop_arith_c_fn(BopArithOp op) {
  switch (op) {
    case BARITH_INT_ADD:       return "sp_int_add";
    case BARITH_INT_SUB:       return "sp_int_sub";
    case BARITH_INT_MUL:       return "sp_int_mul";
    case BARITH_INT_DIV:       return "sp_idiv";
    case BARITH_INT_MOD:       return "sp_imod";
    case BARITH_INT_POW:       return "sp_int_pow";
    case BARITH_FLOAT_MOD:     return "sp_fmod";
    case BARITH_FLOAT_MOD_INT: return "sp_fmod_intdiv";
    case BARITH_FLOAT_POW:     return "sp_float_pow";
    case BARITH_FLOAT_ADD: case BARITH_FLOAT_SUB: case BARITH_FLOAT_MUL: case BARITH_FLOAT_DIV:
    case BARITH_NONE: return NULL;
  }
  return NULL;
}
