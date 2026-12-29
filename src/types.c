#include "types.h"
#include "builtin_ops.h"
#include "builtin_names.h"
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int sp_int_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}

int sp_str_ptr_cmp(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* ---- The boxed-receiver face table (see types.h) ---- */
static const PolyFace ty_poly_face_tbl[] = {
  /* Random stored in a mixed container keeps its instance surface. The
     typed call also checks invalid counts; bytes without arguments belongs
     to String and keeps its existing dispatch. */
  {"rand", PF_RANDOM, 0, -1, -1},
  {"bytes", PF_RANDOM, 1, -1, -1},
  {"random_number", PF_RANDOM, 1, 1, -1},
  {"seed", PF_RANDOM, 0, -1, -1},
  /* (state is private: a send reaches it, a call with a receiver raises, as the typed call does) */
  {"state", PF_RANDOM, 0, -1, -1},
  /* String value-form mutators: the non-bang transform runs against the
     unboxed contents and the result is written back through the box. */
  /* (gsub!(pattern) with no block is no edit: an Enumerator, as gsub's) */
  {"gsub!", PF_STRING | PF_STR_BANG | PF_ENC, 0, -1, 1}, {"gsub!", PF_STRING | PF_STR_BANG | PF_ENC, 0, 0, 0},
  {"gsub!", PF_STRING | PF_STR_BANG | PF_ENC, 2, -1, 0}, {"sub!", PF_STRING | PF_STR_BANG | PF_ENC, 0, -1, -1},
  {"upcase!", PF_STRING | PF_STR_BANG, 0, -1, -1}, {"downcase!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"capitalize!", PF_STRING | PF_STR_BANG, 0, -1, -1}, {"swapcase!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"strip!", PF_STRING | PF_STR_BANG, 0, -1, -1}, {"lstrip!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"rstrip!", PF_STRING | PF_STR_BANG, 0, -1, -1}, {"chomp!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"chop!", PF_STRING | PF_STR_BANG, 0, -1, -1}, {"squeeze!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"tr!", PF_STRING | PF_STR_BANG | PF_ENC, 0, -1, -1}, {"delete!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"tr_s!", PF_STRING | PF_STR_BANG | PF_ENC, 0, -1, -1}, {"delete_prefix!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"delete_suffix!", PF_STRING | PF_STR_BANG, 0, -1, -1},
  {"succ!", PF_STRING | PF_STR_BANG | PF_STR_SELF, 0, -1, -1},
  {"next!", PF_STRING | PF_STR_BANG | PF_STR_SELF, 0, -1, -1},
  /* The rest of the String surface. `partition` qualifies only in its
     one-argument form: Enumerable#partition takes none. A block there is
     String#partition's to ignore, as a `&b` a send or a forwarder hands on
     (`o.__send__(m, *a, &b)`): without it the call took Enumerable's row,
     which raised for the argument. */
  {"squeeze", PF_STRING, 0, 0, 0}, {"byteindex", PF_STRING, 1, 2, 0}, {"byterindex", PF_STRING, 1, 2, 0},
  {"partition", PF_STRING, 1, 1, -1}, {"rpartition", PF_STRING, 1, 1, -1},
  {"hex", PF_STRING, 0, 0, 0}, {"oct", PF_STRING, 0, 0, 0}, {"tr_s", PF_STRING, 2, 2, 0},
  {"crypt", PF_STRING, 1, 1, 0}, {"casecmp", PF_STRING, 1, 1, 0}, {"casecmp?", PF_STRING, 1, 1, 0},
  /* The names Integer alone owns -- and step, which a Float receiver owns
     too: two owners, dispatched on the box's tag at run time, so a boxed
     `2.5.step(9, 3)` reaches the Float emitter rather than being truncated
     to an sp_int (#4763). The block form only: the blockless form answers an
     Enumerator neither typed emitter builds from a box. */
  /* digits, pred, bit_length, ceildiv, pow and gcdlcm were rows here: the
     narrowing to sp_int truncated a Bignum; they answer by the box's tag now
     (sp_poly_int_*, #4665) */
  {"times", PF_INT, 0, 0, 1}, {"upto", PF_INT, 1, 1, 1}, {"downto", PF_INT, 1, 1, 1},
  {"step", PF_INT | PF_FLOAT | PF_RATIONAL, 0, 2, 1},   /* no limit: the endless Integer walk (the Float arm declines it) */
  /* the blockless form materializes the sequence the way the typed
     emitters do (an Integer or a Float array), boxed since the arms
     disagree, so `.to_a` / `.map` read it as the Enumerator's answer (#4779);
     an Integer or Float Range's step(n) materializes the same way */
  {"step", PF_INT | PF_FLOAT | PF_RATIONAL | PF_RANGE | PF_FRANGE, 1, 2, 0},
  /* with no argument at all, a step of 1 as an Enumerator: a number's
     endless walk, a Range's members (sp_poly_step_noarg) */
  {"step", PF_INT | PF_FLOAT | PF_RATIONAL | PF_RANGE | PF_FRANGE, 0, 0, 0},
  /* a String Range's blockless step answers an Enumerator, built by its
     own rows: with no row here a boxed one was a NoMethodError */
  {"step", PF_SRANGE, 0, 1, 0},
  /* A Range of each kind owns step and bsearch with a block: unboxed to its
     own by-value struct, the typed emitter walks it. A blockless step(n)
     takes the row above; blockless bsearch answers an Enumerator no typed
     emitter builds.
     An Array owns bsearch too: a row for the name decides every receiver
     kind, so leaving it out made a boxed Array's bsearch a NoMethodError.
     A String Range's bsearch is its TypeError, raised by its own row. */
  {"step", PF_RANGE | PF_FRANGE | PF_SRANGE | PF_TRANGE | PF_ORANGE, 0, 1, 1},
  {"bsearch", PF_ARRAY | PF_ARRAY_LIVE | PF_RANGE | PF_FRANGE | PF_SRANGE, 0, 0, 1},
  /* bsearch_index with a block is Array's alone (a Range has none) */
  {"bsearch_index", PF_ARRAY | PF_ARRAY_LIVE, 0, 0, 1},
  /* minmax is Range's own, read off the endpoints (a Float Range cannot be
     walked), beside the Enumerable row below that walks a collection */
  {"minmax", PF_RANGE | PF_FRANGE | PF_SRANGE | PF_ORANGE, 0, 0, -1},
  /* The Enumerable names a boxed receiver shares with Array: its elements
     (a hash's [key, value] pairs) materialize into a poly array once. */
  {"minmax", PF_ENUM, 0, -1, -1}, {"tally", PF_ENUM, 0, -1, -1},
  {"group_by", PF_ENUM, 0, -1, 1}, {"partition", PF_ENUM, 0, -1, 1},
  {"each_with_object", PF_ENUM, 0, -1, 1}, {"chunk_while", PF_ENUM, 0, -1, 1},
  {"slice_when", PF_ENUM, 0, -1, 1},
  /* the pattern forms: the materialized groups of the elements (emit_op_array_slice_groups) */
  {"slice_before", PF_ENUM, 1, 1, 0}, {"slice_after", PF_ENUM, 1, 1, 0},
  /* Names served by unboxing to an Array, on an Array at run time; a mutator
     writes its result back into a typed original. */
  {"sort!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, -1}, {"sort_by!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 1},
  {"rotate!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 1, 0}, {"uniq!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, -1},
  {"shuffle!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 0},
  {"flatten!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 1, 0}, {"fill", PF_ARRAY | PF_MUT | PF_VAL_SELF, 1, 3, 0},
  {"fill", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 2, 1},
  {"to_ary", PF_ARRAY, 0, 0, 0}, {"transpose", PF_ARRAY, 0, 0, 0},
  /* (no Enumerable names: a Hash, a String or a Range has none of them) */
  {"product", PF_ARRAY, 0, -1, -1},
  {"combination", PF_ARRAY, 0, -1, -1}, {"permutation", PF_ARRAY, 0, -1, -1},
  /* and the Enumerable names that had no arm at all */
  {"grep", PF_ENUM, 1, 1, -1}, {"minmax_by", PF_ENUM, 0, 0, 1},
  /* The String mutators String alone owns. */
  {"setbyte", PF_STRING | PF_MUT, 2, 2, 0}, {"scrub!", PF_STRING | PF_MUT | PF_VAL_SELF | PF_SAME_OK | PF_STR_TYPED | PF_STR_SELF, 0, 1, -1},
  {"bytesplice", PF_STRING | PF_MUT | PF_VAL_SELF | PF_ENC, 2, 5, 0},
  /* The names String and Array share: the receiver's run-time kind picks
     the arm. concat's arguments are of the receiver's own kind in CRuby
     (a String concatenates Strings, an Array Arrays), so an argument the
     inference has typed as the other kind rules that arm out. */
  /* (a block, which CRuby ignores, takes the rows too, as the typed arms
     take it: `a.prepend { }` on a boxed Array raised NoMethodError) */
  {"concat", PF_STRING | PF_MUT | PF_ARGS_OWN | PF_VAL_SELF | PF_SPREAD, 0, -1, -1},
  {"concat", PF_ARRAY | PF_MUT | PF_VAL_SELF | PF_ARGS_OWN | PF_SPREAD, 0, -1, -1},
  {"prepend", PF_STRING | PF_MUT | PF_ARGS_OWN | PF_VAL_SELF | PF_SPREAD, 0, -1, -1},
  {"prepend", PF_ARRAY | PF_MUT | PF_VAL_SELF | PF_SPREAD, 0, -1, -1},
  {"reverse!", PF_STRING | PF_MUT | PF_VAL_SELF | PF_STR_TYPED | PF_STR_SELF, 0, 0, 0}, {"reverse!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 0},
  {"slice!", PF_STRING | PF_MUT, 1, 2, 0}, {"slice!", PF_ARRAY | PF_MUT, 1, 2, 0},
  /* The Hash mutators, on a Hash at run time; a typed variant takes the
     result back from the general copy it was normalized to, and the value is
     the box, since the copy is detached once written back. Their arguments
     are Hashes. */
  {"merge!", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, -1}, {"merge!", PF_HASH | PF_MUT | PF_VAL_SELF | PF_ARGS_OWN, 1, -1, 0},
  {"update", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, -1}, {"update", PF_HASH | PF_MUT | PF_VAL_SELF | PF_ARGS_OWN, 1, -1, 0},
  /* The names Array and Hash share: the receiver's run-time kind picks the
     arm. The in-place filters take their block; of the blockless names,
     assoc, rassoc and fetch_values keep their last-resort Hash rows below, so
     a splat or a block still reaches the read-only face; compact! never had
     one. */
  {"select!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 1}, {"select!", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 1},
  {"filter!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 1}, {"filter!", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 1},
  {"reject!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 1}, {"reject!", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 1},
  {"keep_if", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 1}, {"keep_if", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 1},
  {"delete_if", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 1}, {"delete_if", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 1},
  {"compact!", PF_ARRAY | PF_MUT | PF_VAL_SELF, 0, 0, 0}, {"compact!", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 0},
  /* The Hash mutators that were not rows and raised NoMethodError through
     a box. The setters answer their argument the way the typed emitter
     renders them, `default_proc=` the receiver. `shift` and `replace` are
     names an Array (and a String) own too, and stay with the runtime
     helpers that dispatch on the box's kind (sp_poly_shift,
     sp_poly_replace_any); the bang transforms are `replace` calls by the
     time codegen sees them (analyze.c), so they reach it too. */
  {"rehash", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 0}, {"compare_by_identity", PF_HASH | PF_MUT | PF_VAL_SELF, 0, 0, 0},
  {"default=", PF_HASH | PF_MUT, 1, 1, 0}, {"default_proc=", PF_HASH | PF_MUT | PF_VAL_SELF, 1, 1, 0},
  {"assoc", PF_ARRAY, 1, 1, 0}, {"assoc", PF_HASH, 1, 1, 0},
  {"rassoc", PF_ARRAY, 1, 1, 0}, {"rassoc", PF_HASH, 1, 1, 0},
  {"fetch_values", PF_ARRAY, 0, 0, -1}, {"fetch_values", PF_ARRAY, 1, -1, 0},
  {"fetch_values", PF_HASH, 0, 0, -1}, {"fetch_values", PF_HASH, 1, -1, 0},
  /* ...and the block form, the block's value for a missing index or key */
  {"fetch_values", PF_ARRAY, 1, -1, 1}, {"fetch_values", PF_HASH, 1, -1, 1},
  /* fetch's block form: the dispatch that serves the argument forms has no
     block to call on a miss */
  {"fetch", PF_ARRAY, 1, 2, 1}, {"fetch", PF_HASH, 1, 2, 1},
  /* The read-only Hash/Enumerable face. */
  {"dig", PF_HASH | PF_LAST, 0, -1, -1}, {"value?", PF_HASH | PF_LAST, 0, -1, -1}, {"has_value?", PF_HASH | PF_LAST, 0, -1, -1},
  {"invert", PF_HASH | PF_LAST, 0, -1, -1}, {"assoc", PF_HASH | PF_LAST, 0, -1, -1}, {"rassoc", PF_HASH | PF_LAST, 0, -1, -1}, {"key", PF_HASH | PF_LAST, 0, -1, -1},
  {"filter_map", PF_HASH | PF_LAST, 0, -1, -1}, {"each_with_object", PF_HASH | PF_LAST, 0, -1, -1},
  {"group_by", PF_HASH | PF_LAST, 0, -1, -1}, {"partition", PF_HASH | PF_LAST, 0, -1, -1}, {"zip", PF_HASH | PF_LAST, 0, -1, -1},
  {"reduce", PF_HASH | PF_LAST, 0, -1, -1}, {"inject", PF_HASH | PF_LAST, 0, -1, -1}, {"find_all", PF_HASH | PF_LAST, 0, -1, -1},
  {"take", PF_HASH | PF_LAST, 0, -1, -1}, {"drop", PF_HASH | PF_LAST, 0, -1, -1}, {"select", PF_HASH | PF_LAST, 0, -1, -1},
  {"filter", PF_HASH | PF_LAST, 0, -1, -1}, {"reject", PF_HASH | PF_LAST, 0, -1, -1}, {"compact", PF_HASH | PF_LAST, 0, -1, -1},
  {"slice", PF_HASH | PF_LAST, 0, -1, -1}, {"except", PF_HASH | PF_LAST, 0, -1, -1}, {"values_at", PF_HASH | PF_LAST, 0, -1, -1},
  {"fetch_values", PF_HASH | PF_LAST, 0, -1, -1}, {"entries", PF_HASH | PF_LAST, 0, -1, -1}, {"flatten", PF_HASH | PF_LAST, 0, -1, -1},
  {"first", PF_HASH | PF_LAST, 0, -1, -1}, {"each_pair", PF_HASH | PF_LAST, 0, -1, -1}, {"each_key", PF_HASH | PF_LAST, 0, -1, -1},
  {"each_value", PF_HASH | PF_LAST, 0, -1, -1}, {"transform_values", PF_HASH | PF_LAST, 0, -1, -1},
  {"transform_keys", PF_HASH | PF_LAST, 0, -1, -1}, {"tally", PF_HASH | PF_LAST, 0, -1, -1},
  {"chunk_while", PF_HASH | PF_LAST, 0, -1, -1}, {"flat_map", PF_HASH | PF_LAST, 0, -1, -1},
  {"collect_concat", PF_HASH | PF_LAST, 0, -1, -1}, {"none?", PF_HASH | PF_LAST, 0, -1, -1}, {"one?", PF_HASH | PF_LAST, 0, -1, -1},
  /* the readers of a hash's default, and deconstruct_keys */
  {"deconstruct_keys", PF_HASH | PF_LAST, 0, -1, -1}, {"default", PF_HASH | PF_LAST, 0, -1, -1}, {"default_proc", PF_HASH | PF_LAST, 0, -1, -1},
  /* The zero-argument forms of names whose boxed arms were written for one
     argument or more: the typed emitter of each owner answers them, so a
     row sends the box there (a Hash's merge, an Array's values_at / union /
     difference / intersection / zip, the blockless index family and
     sort_by, slice, the String's start_with? / end_with? / dedup / encode!). */
  {"merge", PF_HASH, 0, 0, -1},
  /* and merge's spread form, whose operands the boxed arm read as one
     (`x.merge(*hs)` passed the list itself, a TypeError): the typed
     emitter spreads them. A plain merge keeps its boxed arm. */
  {"merge", PF_HASH | PF_SPREAD | PF_SPREAD_ONLY, 0, -1, -1},
  /* and merge!'s and update's, blockless, which the typed emitter walks the list for */
  {"merge!", PF_HASH | PF_MUT | PF_VAL_SELF | PF_SPREAD | PF_SPREAD_ONLY, 0, -1, 0},
  {"update", PF_HASH | PF_MUT | PF_VAL_SELF | PF_SPREAD | PF_SPREAD_ONLY, 0, -1, 0},

  {"union", PF_ARRAY, 0, 0, 0}, {"difference", PF_ARRAY, 0, 0, 0}, {"intersection", PF_ARRAY, 0, 0, 0},
  {"zip", PF_ARRAY | PF_HASH | PF_RANGE, 0, 0, 0},
  {"index", PF_ARRAY | PF_STRING, 0, 0, 0}, {"rindex", PF_ARRAY | PF_STRING, 0, 0, 0},
  {"find_index", PF_ARRAY | PF_HASH | PF_RANGE | PF_SRANGE, 0, 0, 0}, {"bsearch", PF_ARRAY | PF_RANGE | PF_FRANGE | PF_SRANGE, 0, 0, 0},
  {"bsearch_index", PF_ARRAY, 0, 0, 0},
  {"sort_by", PF_ARRAY | PF_HASH | PF_RANGE | PF_SRANGE, 0, 0, 0},
  {"slice", PF_ARRAY | PF_STRING | PF_HASH, 0, 0, 0},
  {"start_with?", PF_STRING, 0, 0, 0}, {"end_with?", PF_STRING, 0, 0, 0},
  {"dedup", PF_STRING, 0, 0, 0}, {"encode!", PF_STRING | PF_MUT | PF_VAL_SELF, 0, 0, 0},
  {0, 0, 0, 0, 0}
};
static int face_row_matches(const PolyFace *r, int argc, int has_blk, int plain) {
  if (!plain) return ((r->flags & PF_SPREAD) && (r->blk < 0 || r->blk == (has_blk != 0))) ||
                    (r->argc_min == 0 && r->argc_max < 0 && r->blk != 0);
  if (r->flags & PF_SPREAD_ONLY) return 0;
  if (argc < r->argc_min || (r->argc_max >= 0 && argc > r->argc_max)) return 0;
  return r->blk < 0 || r->blk == (has_blk != 0);
}

unsigned ty_poly_face_owners(const char *name, int argc, int has_blk, int plain, int with_last) {
  unsigned own = 0;
  if (!name) return 0;
  for (const PolyFace *r = ty_poly_face_tbl; r->name; r++) {
    if (!sp_streq(name, r->name)) continue;
    if (!with_last && (r->flags & PF_LAST)) continue;
    if (!face_row_matches(r, argc, has_blk, plain)) continue;
    own |= r->flags;
  }
  return own;
}
unsigned ty_poly_face_owner_flags(const char *name, int argc, int has_blk, int plain, unsigned owner) {
  unsigned fl = 0;
  if (!name) return 0;
  for (const PolyFace *r = ty_poly_face_tbl; r->name; r++) {
    if (!(r->flags & owner) || !sp_streq(name, r->name)) continue;
    if (!face_row_matches(r, argc, has_blk, plain)) continue;
    fl |= r->flags;
  }
  return fl;
}
unsigned ty_str_bang_flags(const char *name) {
  if (!name) return 0;
  for (const PolyFace *r = ty_poly_face_tbl; r->name; r++)
    if ((r->flags & PF_STR_BANG) && sp_streq(name, r->name))
      return r->flags & (PF_STR_BANG | PF_STR_SELF);
  return 0;
}
unsigned ty_str_typed_bang_flags(const char *name) {
  if (!name) return 0;
  /* reverse! and scrub! are String bangs too, answering self, but their
     face rows are the mutator kind's (PF_MUT | PF_VAL_SELF): Array has
     reverse! as well, so a boxed receiver's is either, and answers poly */
  for (const PolyFace *r = ty_poly_face_tbl; r->name; r++)
    if ((r->flags & (PF_STR_BANG | PF_STR_TYPED)) && sp_streq(name, r->name))
      return PF_STR_BANG | (r->flags & (PF_STR_SELF | PF_SAME_OK | PF_ENC));
  return 0;
}
void str_bang_plain(const char *bang, char *out, int n) {
  size_t len = bang ? strlen(bang) : 0;
  if (len && bang[len - 1] == '!') len--;
  if (n <= 0) return;
  if (len >= (size_t)n) len = (size_t)n - 1;
  if (len) memcpy(out, bang, len);
  out[len] = 0;
}
int ty_poly_hash_face_name(const char *nm) {
  if (!nm) return 0;
  for (const PolyFace *r = ty_poly_face_tbl; r->name; r++)
    if ((r->flags & PF_HASH) && (r->flags & PF_LAST) && sp_streq(nm, r->name)) return 1;
  return 0;
}

const char *ty_name(TyKind t) {
  switch (t) {
    case TY_UNKNOWN: return "unknown";
    case TY_VOID:    return "void";
    case TY_NIL:     return "nil";
    case TY_INT:     return "int";
    case TY_BIGINT:  return "bigint";
    case TY_FLOAT:   return "float";
    case TY_STRING:  return "string";
    case TY_SYMBOL:  return "symbol";
    case TY_BOOL:    return "bool";
    case TY_RANGE:   return "range";
    case TY_FLOAT_RANGE: return "float_range";
    case TY_TIME:    return "time";
    case TY_COMPLEX: return "complex";
    case TY_RATIONAL: return "rational";
    case TY_MATCHDATA: return "matchdata";
    case TY_REGEX:     return "regex";
    case TY_EXCEPTION: return "exception";
    case TY_INT_ARRAY:   return "int_array";
    case TY_FLOAT_ARRAY: return "float_array";
    case TY_STR_ARRAY:   return "str_array";
    case TY_POLY_ARRAY:  return "poly_array";
    case TY_INT_ARRAY_ARRAY: return "int_array_array";
    case TY_FLOAT_ARRAY_ARRAY: return "float_array_array";
    case TY_STR_INT_HASH: return "str_int_hash";
    case TY_STR_STR_HASH: return "str_str_hash";
    case TY_INT_INT_HASH: return "int_int_hash";
    case TY_INT_STR_HASH: return "int_str_hash";
    case TY_SYM_POLY_HASH:  return "sym_poly_hash";
    case TY_STR_POLY_HASH:  return "str_poly_hash";
    case TY_POLY_POLY_HASH: return "poly_poly_hash";
    case TY_PROC:    return "proc";
    case TY_CURRY:   return "curry";
    case TY_FIBER:   return "fiber";
    case TY_THREAD:  return "thread";
    case TY_QUEUE:   return "queue";
    case TY_MUTEX:   return "mutex";
    case TY_CONDVAR: return "condvar";
    case TY_RANDOM:  return "random";
    case TY_DIR:     return "dir";
    case TY_ADDRINFO: return "addrinfo";
    case TY_SOCKOPT: return "sockopt";
    case TY_STR_RANGE: return "str_range";
    case TY_TIME_RANGE: return "time_range";
    case TY_OBJ_RANGE: return "obj_range";
    case TY_TMS:     return "tms";
    case TY_PROCESS_STATUS: return "process_status";
    case TY_OPENSTRUCT: return "openstruct";
    case TY_METHOD:  return "method";
    case TY_IO:      return "io";
    case TY_ARGF:    return "argf";
    case TY_ENV:     return "env";
    case TY_ENUMERATOR: return "enumerator";
    case TY_CLASS:   return "class";
    case TY_POLY:    return "poly";
  }
  if (ty_is_obj_array(t)) return "obj_array";
  return "?";
}

static const struct { TyKind kind, key, val; const char *cname; } hash_tbl[] = {
  {TY_STR_INT_HASH, TY_STRING, TY_INT,    "StrInt"},
  {TY_STR_STR_HASH, TY_STRING, TY_STRING, "StrStr"},
  {TY_INT_INT_HASH, TY_INT,    TY_INT,    "IntInt"},
  {TY_INT_STR_HASH, TY_INT,    TY_STRING, "IntStr"},
  {TY_SYM_POLY_HASH,  TY_SYMBOL, TY_POLY, "SymPoly"},
  {TY_STR_POLY_HASH,  TY_STRING, TY_POLY, "StrPoly"},
  {TY_POLY_POLY_HASH, TY_POLY,   TY_POLY, "PolyPoly"},
};

int ty_is_hash(TyKind t) {
  for (unsigned i = 0; i < sizeof hash_tbl / sizeof hash_tbl[0]; i++)
    if (hash_tbl[i].kind == t) return 1;
  return 0;
}
int nil_logic_recv_lacks(TyKind t, const char *name) {
  int op = name && (strcmp(name, "&") == 0 || strcmp(name, "|") == 0 || strcmp(name, "^") == 0);
  return op && (t == TY_STRING || ty_is_hash(t) || (ty_is_array(t) && strcmp(name, "^") == 0));
}
TyKind ty_hash_of(TyKind key, TyKind val) {
  /* Select the Hash by Ruby type. The runtime keeps frozen String
     keys as bytes and stores String values as handles. */
  for (unsigned i = 0; i < sizeof hash_tbl / sizeof hash_tbl[0]; i++)
    if (hash_tbl[i].key == key && hash_tbl[i].val == val) return hash_tbl[i].kind;
  return TY_UNKNOWN;
}
TyKind ty_hash_key(TyKind h) {
  for (unsigned i = 0; i < sizeof hash_tbl / sizeof hash_tbl[0]; i++)
    if (hash_tbl[i].kind == h) return hash_tbl[i].key;
  return TY_UNKNOWN;
}
TyKind ty_hash_val(TyKind h) {
  for (unsigned i = 0; i < sizeof hash_tbl / sizeof hash_tbl[0]; i++)
    if (hash_tbl[i].kind == h) return hash_tbl[i].val;
  return TY_UNKNOWN;
}
const char *ty_hash_cname(TyKind h) {
  for (unsigned i = 0; i < sizeof hash_tbl / sizeof hash_tbl[0]; i++)
    if (hash_tbl[i].kind == h) return hash_tbl[i].cname;
  return NULL;
}

int ty_is_numeric(TyKind t) { return t == TY_INT || t == TY_BIGINT || t == TY_FLOAT; }
int ty_is_string(TyKind t) { return t == TY_STRING; }
/* Kinds that can never answer #call: composing one is CRuby's TypeError
   (callable object is expected). A user object stays out -- it may define
   call -- as do poly/unknown, whose value is decided at run time. */
int ty_never_callable(TyKind t) {
  return t == TY_INT || t == TY_FLOAT || t == TY_BIGINT || t == TY_RATIONAL ||
         t == TY_COMPLEX || t == TY_STRING ||
         t == TY_SYMBOL || t == TY_BOOL ||
         t == TY_NIL || t == TY_RANGE || t == TY_FLOAT_RANGE ||
         t == TY_STR_RANGE || t == TY_TIME_RANGE || t == TY_OBJ_RANGE || t == TY_REGEX || t == TY_TIME ||
         t == TY_MATCHDATA || t == TY_EXCEPTION || t == TY_IO ||
         t == TY_ENUMERATOR || ty_is_array(t) || ty_is_obj_array(t) ||
         ty_is_hash(t);
}
/* Kinds whose value never compares with an Integer (Integer#upto's limit):
   the builtins above but the numbers, and a Proc. */
int ty_never_compares_int(TyKind t) {
  return (ty_never_callable(t) || t == TY_PROC) && !ty_is_numeric(t) &&
         t != TY_RATIONAL && t != TY_COMPLEX;
}
const char *ty_slot_check_fn(TyKind t) {
  switch (t) {
  case TY_INT: return "sp_slot_oint_ck";
  case TY_FLOAT: return "sp_slot_ofloat_ck";
  case TY_STRING: return "sp_slot_strbuf_ck";
  case TY_BOOL: return "sp_slot_bool_ck";
  case TY_SYMBOL: return "sp_slot_sym_ck";
  default: return NULL;
  }
}
int ty_is_array(TyKind t) {
  return t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY ||
         t == TY_STR_ARRAY || t == TY_POLY_ARRAY || t == TY_INT_ARRAY_ARRAY ||
         t == TY_FLOAT_ARRAY_ARRAY;
}
int array_new_copies(TyKind t) {
  return t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY || t == TY_STR_ARRAY || t == TY_POLY_ARRAY;
}
TyKind ty_array_of(TyKind elem) {
  switch (elem) {
    case TY_INT:    return TY_INT_ARRAY;
    case TY_FLOAT:  return TY_FLOAT_ARRAY;
    case TY_STRING: return TY_STR_ARRAY;
    /* An element type that is not yet known is not the same as an element
       type that is anything: while the fixpoint runs, keep the array at
       bottom so the slots it flows into wait for the real element type
       instead of locking onto the poly array. Producers reach this from
       every direction -- a literal whose elements are calls not yet typed,
       a `map` whose block return is not yet typed -- so the rule belongs
       here rather than at each of them. See g_infer_optimistic. */
    case TY_UNKNOWN: return g_infer_optimistic ? TY_UNKNOWN : TY_POLY_ARRAY;
    default:        return TY_POLY_ARRAY;
  }
}
TyKind ty_array_elem(TyKind arr) {
  switch (arr) {
    case TY_INT_ARRAY:       return TY_INT;
    case TY_FLOAT_ARRAY:     return TY_FLOAT;
    case TY_STR_ARRAY:       return TY_STRING;
    case TY_INT_ARRAY_ARRAY: return TY_INT_ARRAY;
    case TY_FLOAT_ARRAY_ARRAY: return TY_FLOAT_ARRAY;
    default:
      /* a narrowed object array holds one class, unboxed (#4846) */
      if (ty_is_obj_array(arr)) return ty_object(ty_obj_array_class(arr));
      return TY_POLY;
  }
}

/* A builtin whose result follows its receiver's kind, called on a yield
   whose block answers different kinds at different call sites
   (`def w = yield.first` with an Integer Array block at one site and a
   String Array one at another). The inlined call is lowered per site from
   that site's receiver, so it emits an sp_int at one and a const char * at
   the other, while the slot it lands in was typed from one site only: the C
   did not compile, or a Float site's 1.5 was stored into an sp_int as 1.
   This names, per receiver kind, what that lowering produces -- the same
   type the analyzer answers for the call on a receiver of that kind alone
   (`[1.5].first` is a Float, `["a"].sort` a String Array) -- for the kinds
   whose lowering is a plain value of one kind. Two families: the element
   readers answer the array's element, and the copies and reorderings answer
   the receiver's own kind. A pair left out here keeps the yield's single
   typing, as before. `dig` with one index answers the array's element --
   same as `[]` -- since `builtin_ops.c`'s own `BOP_ANY_ARRAY "dig" 1 1` row
   lowers it to the same nilable-aware getter (`sp_$AArray_get$O`) `[]`
   uses, confirmed with `--emit-types` on a direct (non-yield) `arr.dig(0)`:
   `int`, `nullable: true`, not poly. Only `dig` with two or more indices
   (that row's `2 127` sibling) is poly, since a second level of navigation
   is not guaranteed to be a plain scalar.
   `promote` (the `--int-overflow=promote` flag) answers a different type
   for `succ`'s Integer site, and an Integer Array's `sum`, than the
   default (raise) mode: a receiver that is not a known constant promotes
   past the word to a boxed Bignum, which the non-yield path already does
   (`infer_numeric_call`'s `succ`/`next`/`abs` arm) and a yield's receiver,
   never a compile-time constant, always takes. `succ` on a String or
   Symbol site, and `sum` on a Float or String Array site, are unaffected
   by `promote` -- confirmed each with `--emit-types` on a direct call
   before writing its arm, not assumed from the pattern the Integer cases
   follow. `sum` itself is answered by `fold_sum_type` (below), already
   shaped for this: a Float or String Array's `sum` answers poly in BOTH
   modes (the default Integer(0) seed's mismatch with a non-Integer
   element, not a promote-mode rule -- a String Array's boxed path raises
   CRuby's TypeError at runtime, same as the direct, non-yield call). */
static int ty_recv_is_plain_array(TyKind t) {
  return t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY || t == TY_STR_ARRAY;
}
/* bop_find_arg's BopArgKind callback: ud points at a two-element array
   holding arg0 and arg1, so a row guarded on either argument's kind
   (bop_find_stage checks both) can still be matched -- a lookup that
   only ever supplied arg0 found the first unguarded row instead of a
   row guarded on arg1, e.g. a two-argument IO#set_encoding row. */
static TyKind bop_arg01_kind(const void *ud, int i) {
  return i == 0 || i == 1 ? ((const TyKind *)ud)[i] : TY_UNKNOWN;
}
/* g_promote_mode gates a scattered, open-ended set of arms across
   analyze_infer.c/analyze.c for a numeric scalar receiver -- pred, the
   div/divmod/modulo family (Integer with a Float or poly argument, and
   Float's own div), pow, to_i, <<, and others, found piecemeal rather
   than from one table. An earlier version of this guard denylisted
   names by hand and missed pred and the div family outright, a fresh
   review found the miss by running those exact calls through a yield
   receiver under --int-overflow=promote and comparing to CRuby directly
   (four programs that matched CRuby on the unfixed compiler started
   raising RangeError once this generic path started answering them with
   the row's plain, non-promoting result). A name denylist cannot be
   trusted to enumerate every such arm as new ones are added elsewhere;
   gating by receiver kind instead is structural and can't miss one:
   none of the names this generic path was written to answer
   (sort!/reverse!/rotate/shuffle/sample/take/drop/first(n)/last(n)/fetch)
   ever operate on a scalar numeric receiver, and clamp -- the only
   numeric-receiver name reaching this function at all -- is answered by
   its own hand-written arm above, which always returns before this
   check runs. Excluding every numeric scalar receiver under promote
   mode here therefore loses nothing this generic path exists for. */
static int bop_result_excluded_for_promote(TyKind recv, int promote) {
  return promote && (recv == TY_INT || recv == TY_FLOAT || recv == TY_BIGINT);
}
/* The names the generic bop_rows fallback below may answer for -- each
   verified with its own RED (compile failure on differing-kind yield
   sites) then GREEN test, not merely "the table has a concrete row for
   it". A name not on this list never reaches the fallback, however
   concrete its own bop_rows row looks; see the fallback's own comment
   for why that distinction matters (inspect has a concrete row too, and
   broke a real program once let through unverified). */
static int bop_result_fallback_allowed(const char *name) {
  return !strcmp(name, "sort!") || !strcmp(name, "reverse!") ||
         !strcmp(name, "rotate") || !strcmp(name, "shuffle") ||
         !strcmp(name, "first") || !strcmp(name, "last") ||
         !strcmp(name, "take") || !strcmp(name, "drop") ||
         !strcmp(name, "fetch") || !strcmp(name, "sample") ||
         /* K-033: each verified with its own RED/GREEN test, same as above.
            dig and fetch(1,2) stay OFF this list on purpose -- Hash's own
            bop_rows row for either is a placeholder TY_UNKNOWN, not yet a
            real answer, so adding them here would change nothing (bop_result
            below declines a TY_UNKNOWN row) and falsely suggest they were
            verified. */
         !strcmp(name, "[]") || !strcmp(name, "slice") ||
         !strcmp(name, "delete") || !strcmp(name, "delete_at") ||
         !strcmp(name, "assoc") || !strcmp(name, "rassoc") ||
         !strcmp(name, "values_at") || !strcmp(name, "pop") ||
         !strcmp(name, "shift") ||
         /* K-034: the one-argument forms of names whose 0-arg form is
            already answered above (by yield_site_listed, not this
            allowlist) -- flatten(n)/max(n)/min(n) each have their own
            concrete row for argc 0..1 (BOPR_SELF/BOPE_ARRAY_NMIN), and
            insert(n) (one index, no values to insert) is BOPR_SELF, "self,
            or FrozenError" -- none of the four was ever on this allowlist,
            so the argument form fell through unanswered even though the
            0-arg form already worked. A Hash receiver's own row for
            max(n)/min(n) stays a TY_UNKNOWN placeholder (same as the 0-arg
            form before the top-of-function redirect answers it) and Hash
            has no #insert at all, so this allowlist addition only ever
            resolves a plain-Array site for these two; a Hash site among
            them is left exactly as unanswered as before. */
         !strcmp(name, "flatten") || !strcmp(name, "max") || !strcmp(name, "min") ||
         !strcmp(name, "insert") || !strcmp(name, "prepend") ||
         /* K-035: slice!(start, length)'s two-argument form -- String and
            Array both have a concrete row for it (BOPE_STRING_SLICE /
            BOPR_SELF), same shape as "slice" above, just never added
            alongside it. A String site mixed with Array ones compiles now,
            but on a literal still hits #2332's frozen-literal limitation at
            runtime, same as every other mutator this family has fixed. */
         !strcmp(name, "slice!") ||
         /* K-036: rotate!(n) -- its own row is BOPR_SELF for a plain Array
            at every argc (0..127, same row as the 0-arg form yield_site_
            listed now answers), but the 0-arg form's success does not
            reach this argc>=1 allowlist on its own; verified with its own
            RED (differing-kind sites, raw C pointer-type error) then
            GREEN test, same as every other name here. */
         !strcmp(name, "rotate!");
}
/* Whether a yield site answers `name` on a receiver of kind recv from the
   builtin-op rows rather than from a rule of its own: 1 for a listed pair,
   0 for a listed name whose receiver is not one of its kinds (the site keeps
   the yield's single typing), -1 for a name not listed. This list, not the
   rows, is the set of pairs a yield may widen to poly: the rows answer
   kinds beyond these (a poly Array's `first`, Complex#abs), and widening
   those sites would change what is emitted. Every listed pair has a row
   that states its kind. */
static int yield_site_listed(const char *name, TyKind recv) {
  int num = recv == TY_INT || recv == TY_FLOAT;
  if (!strcmp(name, "abs") || !strcmp(name, "magnitude")) return num;
  /* String#-@/#+@ are the deduplicated-frozen and unfrozen-copy String
     respectively, so a String site belongs to both too; a String has no
     abs or magnitude. +@ was never listed here at all before K-035 (its
     own bop_rows row was also a TY_UNKNOWN placeholder, fixed alongside
     this), unlike -@ which already was. */
  if (!strcmp(name, "-@") || !strcmp(name, "+@")) return num || recv == TY_STRING;
  /* (each answers a Hash as well as an Array: the copy, or the receiver) */
  if (!strcmp(name, "itself") || !strcmp(name, "dup") || !strcmp(name, "clone") || !strcmp(name, "freeze"))
    return num || recv == TY_STRING || recv == TY_SYMBOL || ty_is_array(recv) || ty_is_hash(recv);
  /* capitalize/downcase/upcase/swapcase: String and Symbol both have a
     concrete own-kind row (K-033). Before this entry, neither site was
     ever answered here, so the whole yield stayed unwidened and the
     second site's value got forced through the first site's own concrete
     representation (a String read on a freshly re-interned Symbol, reading as
     NULL) -- a silently wrong value, not a compile failure, because
     String's and Symbol's C representations both happen to coexist inside
     the same narrow (non-poly) slot without the compiler ever noticing
     the clash. Listing both here lets yield_recv_builtin_every_site see
     every site answered and widen properly, the same fix shape as itself
     above, this time for two kinds that were never touched by this table
     at all rather than one kind (Hash) missing from an existing list. */
  if (!strcmp(name, "capitalize") || !strcmp(name, "downcase") ||
      !strcmp(name, "upcase") || !strcmp(name, "swapcase"))
    return recv == TY_STRING || recv == TY_SYMBOL;
  if (!strcmp(name, "sort") || !strcmp(name, "reverse") || !strcmp(name, "uniq") ||
      !strcmp(name, "last") || !strcmp(name, "min") || !strcmp(name, "max") ||
      !strcmp(name, "pop"))
    return ty_recv_is_plain_array(recv);
  /* rotate!: its own row is already BOPR_SELF for a plain Array (every
     argc, unlike push/append/unshift below) -- never gated here before
     (kilau K-036), so a bare `yield.rotate!` across differing Array-kind
     sites failed to compile with a raw C pointer-type error, the same
     shape minmax had in K-033. push/append/unshift are NOT listed here:
     their row is TY_UNKNOWN on purpose (a direct, non-yield multi-arg
     push of a mismatched-kind element, e.g. an IntArray's push("s"),
     relies on that placeholder to answer poly rather than the receiver's
     narrow kind -- confirmed by a real regression, test/
     array_push_lift_splat.rb, when this fix first tried widening their
     row to BOPR_SELF instead of adding a dedicated 0-arg arm below). */
  if (!strcmp(name, "rotate!")) return ty_recv_is_plain_array(recv);
  /* first/shift's own row states a Hash kind too (the [key, value] pair --
     K-033/kilau), unlike min/max/uniq/minmax above, whose Hash row is a
     placeholder TY_UNKNOWN (bop_result below declines it, so listing Hash
     here for those would still answer nothing -- only a name whose row is
     concrete for Hash belongs on this side of the list). */
  if (!strcmp(name, "first") || !strcmp(name, "shift"))
    return ty_recv_is_plain_array(recv) || ty_is_hash(recv);
  /* clear: BOPR_SELF for a plain Array (K-033) AND for a String (#2332),
     AND BOPR_SELF for a Hash (K-033) -- the only name in this family whose
     row is concrete for all three. K-033's own fix added the Hash case but
     missed that String answers #clear too (kilau K-034): a site mix
     including a String failed to compile the same way a Hash-less mix did
     before K-033. flatten's own row is TY_POLY_ARRAY, concrete for a plain
     Array and a Hash (K-033), but String has no #flatten. */
  if (!strcmp(name, "clear"))
    return ty_recv_is_plain_array(recv) || ty_is_hash(recv) || recv == TY_STRING;
  if (!strcmp(name, "flatten")) return ty_recv_is_plain_array(recv) || ty_is_hash(recv);
  /* compact/to_a: each has its own concrete Hash row (BOPE_HASH_COMPACT,
     BOPE_HASH_TO_A), same shape as clear/flatten above, just never gated
     for a Hash receiver until now (kilau K-034). */
  if (!strcmp(name, "compact") || !strcmp(name, "to_a"))
    return ty_recv_is_plain_array(recv) || ty_is_hash(recv);
  /* entries/fetch_values: concrete for both a plain Array and a Hash (the
     only two receiver kinds either name answers on at all); never gated
     here before K-034. */
  if (!strcmp(name, "entries") || !strcmp(name, "fetch_values"))
    return ty_recv_is_plain_array(recv) || ty_is_hash(recv);
  /* concat: BOPR_SELF for a plain Array, and (#2309) for a String too --
     neither was ever gated here before K-034, so even two plain Array
     sites of differing element kind failed to compile. */
  if (!strcmp(name, "concat")) return ty_recv_is_plain_array(recv) || recv == TY_STRING;
  /* deconstruct/difference/intersection/to_ary/union: each exists only on
     Array among this table's kinds (no String, Symbol or Hash row) --
     never gated here before K-034, same "nobody tried the base case" gap
     minmax turned out to have in K-033. */
  if (!strcmp(name, "deconstruct") || !strcmp(name, "difference") ||
      !strcmp(name, "intersection") || !strcmp(name, "to_ary") || !strcmp(name, "union"))
    return ty_recv_is_plain_array(recv);
  /* minmax was never listed here at all (K-033) -- an Int Array site beside
     a String Array one failed to compile even with no Hash anywhere in the
     picture, a plainer bug than the Hash-specific one below. */
  if (!strcmp(name, "minmax")) return ty_recv_is_plain_array(recv);
  return -1;
}
int ty_recv_builtin_result(const char *name, int argc, TyKind arg0, TyKind arg1,
                            int range_has_float_bound, TyKind recv, int promote, TyKind *out,
                            const struct BuiltinOp **row) {
  if (!name) return 0;
  if (row) *row = NULL;
  if (argc == 0) {
    /* min/max/uniq on a Hash site: the normal (non-yield) call path already
       answers these correctly (hash_enum_redispatch, analyze_infer.c) by
       treating the Hash's materialized [key, value] pairs as a Poly Array
       -- min/max answer one pair (poly), uniq answers an array of pairs
       (poly array). This table is only ever consulted for a BLOCKLESS call
       (yield_builtin_method_site_type's own guard), so the blockless-
       always-redispatches condition hash_enum_redispatch checks for these
       names is unconditionally true here; it is reproduced inline rather
       than called (it also takes a node id for the block-form names, which
       do not reach this table). The row is looked up in TY_POLY_ARRAY's own
       family, and `recv` passed to bop_result is TY_POLY_ARRAY too (not the
       real Hash kind) -- BOPR_ELEM/BOPR_SELF read it as "the poly array's
       own element/self", exactly the answer a materialized pair array would
       give; min/max/uniq's own BOP_ANY_HASH row stays a TY_UNKNOWN
       placeholder on purpose; it isn't reached here at all, so no row's
       result is misread (K-033).

       minmax deliberately excluded (confirmed empirically, not assumed from
       the pattern the other three follow): a Hash site beside an Array site
       compiles and matches CRuby for min/max/uniq, each verified with their
       own inlined-per-call-site RED/GREEN test, but minmax hits a separate,
       pre-existing boxing gap in the method's own (non-inlined) compiled
       body -- "incompatible pointer types assigning to 'sp_PolyArray *'
       from 'sp_IntArray *'" at the method's own `yield.minmax` line, not at
       either call site. Left as a documented limitation rather than papered
       over; the root cause is in the per-site boxing emitter this fix does
       not touch, not in this table. */
    if (ty_is_hash(recv) &&
        (!strcmp(name, "min") || !strcmp(name, "max") || !strcmp(name, "uniq") ||
         !strcmp(name, "minmax"))) {
      const BuiltinOp *op = bop_find(bop_family_of(TY_POLY_ARRAY), name, 0, 0);
      TyKind r = op ? bop_result(op, TY_POLY_ARRAY) : TY_UNKNOWN;
      if (r == TY_UNKNOWN) return 0;
      *out = r; if (row) *row = op;
      return 1;
    }
    /* A listed name answers from its row: the receiver's own kind for the
       copies, the identities and the reorderings, the element for the
       element readers. */
    int listed = yield_site_listed(name, recv);
    if (listed == 0) return 0;
    if (listed > 0) {
      const BuiltinOp *op = bop_find(bop_family_of(recv), name, 0, 0);
      TyKind r = op ? bop_result(op, recv) : TY_UNKNOWN;
      if (r == TY_UNKNOWN) return 0;
      *out = r; if (row) *row = op;
      return 1;
    }
    /* 0-arg push/append/unshift: each answers self (CRuby's own no-op
       push/append/unshift of nothing). Answered here by name, bypassing
       the row entirely -- their shared bop_rows row states TY_UNKNOWN on
       purpose, read by a direct (non-yield) multi-arg call of a
       mismatched-kind element (an IntArray's push("s")) to fall through
       to a poly answer there; widening that row to BOPR_SELF for this
       fix instead regressed test/array_push_lift_splat.rb, a real,
       unrelated direct call, so this arm leaves the row untouched and
       only ever answers the plain-Array 0-arg yield-receiver case
       (kilau K-036). */
    if (ty_recv_is_plain_array(recv) &&
        (!strcmp(name, "push") || !strcmp(name, "append") || !strcmp(name, "unshift"))) {
      *out = recv;
      return 1;
    }
    /* succ: a String or Symbol site always answers its own kind (String's
       and Symbol's own `succ` bop rows are a fixed result type, no
       receiver-value dependence). An Integer site answers Integer in raise
       (default) mode, poly under --int-overflow=promote -- a yield's
       receiver is never a known constant, so it always takes that mode's
       non-constant path (confirmed with --emit-types on a direct, non-yield
       call: an Integer local read back from an array answers poly under
       promote). next is succ's alias (Integer/String/Symbol each have their
       own separate bop_rows row for the name "next", not "succ" -- the
       `bop_find(recv, name, 0, 0)` below already looks up by `name`, so no
       change needed there); K-024/#9419 fixed 0-arg succ, including a
       Symbol arm, but never added the alias name itself (kilau K-034). */
    if (!strcmp(name, "succ") || !strcmp(name, "next")) {
      if (recv == TY_STRING) *out = TY_STRING;
      else if (recv == TY_SYMBOL) *out = TY_SYMBOL;
      else if (recv == TY_INT) *out = promote ? TY_POLY : TY_INT;
      else return 0;
      /* the kind's row, where it states that answer (not an Integer's under
         promote, which the row does not know) */
      const BuiltinOp *op = bop_find(recv, name, 0, 0);
      if (row && op && bop_result(op, recv) == *out) *row = op;
      return 1;
    }
    /* sum (no seed, no block -- the only shape a yield receiver's inlined
       call takes): fold_sum_type already names this exactly, with the
       default Integer(0) seed every plain kind folds from. An Integer Array
       answers Integer in raise mode and poly under promote (the same
       non-constant-receiver rule succ above follows); a Float Array answers
       poly in BOTH modes (0 + 1.5's seed/element mismatch, not a
       receiver-follows rule -- confirmed with --emit-types on a direct
       [1.5].sum, which is poly whether or not --int-overflow=promote is
       given); a String Array also answers poly, and its boxed path raises
       CRuby's TypeError at runtime (confirmed by running the compiled
       binary), so it is answered here rather than declined like a truly
       unresolvable pair. */
    if (!strcmp(name, "sum") && ty_recv_is_plain_array(recv)) {
      *out = fold_sum_type(TY_INT, ty_array_elem(recv), promote);
      /* the kind's row is the call's: it states every kind's answer but an
         Integer Array's, which it leaves to the mode (bop_result) */
      const BuiltinOp *op = bop_find(bop_family_of(recv), name, 0, 0);
      if (row && op && op->result == BOPR_ARRAY_SUM) *row = op;
      return 1;
    }
    /* No hand-written arm above matched this argc=0 name: fall through
       (instead of returning 0 here) to the generic bop_rows-backed check
       below, which also answers argc=0 names (sort!, reverse!, rotate,
       shuffle, sample). The dig/[] checks right after this block
       self-guard on argc>=1, so they simply no-op for an argc=0 name that
       reaches here. */
  }
  /* min(n)/max(n) on a Hash site: the one-argument form of the redirect
     above, needed separately because that block only runs for argc==0 and
     bop_result_fallback_allowed's own addition for this argument form
     (kilau K-034) only ever resolves a plain-Array site -- a Hash site in
     the same mix was left exactly as unanswered as the 0-arg form was
     before K-033's redirect, and an unanswered site keeps the whole
     method unwidened even though the Array sites alone would have been
     fine. Confirmed CRuby answers {a: 1}.max(2) as [[:a, 1]] (an array of
     up to n pairs), the same "Hash's pairs as a Poly Array" rule as the
     0-arg form, so the row is looked up the same way: in TY_POLY_ARRAY's
     own family at this argc, with `recv` passed to bop_result as
     TY_POLY_ARRAY rather than the real Hash kind. */
  if (argc == 1 && ty_is_hash(recv) && (!strcmp(name, "min") || !strcmp(name, "max"))) {
    const BuiltinOp *op = bop_find(bop_family_of(TY_POLY_ARRAY), name, 1, 0);
    TyKind r = op ? bop_result(op, TY_POLY_ARRAY) : TY_UNKNOWN;
    if (r == TY_UNKNOWN) return 0;
    *out = r; if (row) *row = op;
    return 1;
  }
  /* Unlike succ/sum above, dig ignores `promote`: a one-index dig answers
     the same nilable element `[]` does (below), and `[]` is itself
     promote-independent -- an Integer Array's indexed read stays Integer
     under promote (only arithmetic results that could overflow become
     poly), so dig at one index follows it rather than succ/sum's rule. */
  /* fetch(i, default) (the 2-argument, with-default form): the element
     kind when the default's own type is unknown or already agrees with
     it, poly when it disagrees -- mirrors analyze_infer_recv.c's fetch
     arm exactly (the 1-arg form above, in the generic fallback via
     bop_rows, has no such dependence; this is why the two forms are
     split into separate rows there). A fresh review found this form was
     never actually exercised by the probing that found the rest of this
     family broken, and an earlier ledger ruling wrongly concluded it was
     untouched by this change -- it was broken on both sides, just never
     tested; this arm closes it now that arg1 exists. */
  if (!strcmp(name, "fetch") && argc == 2 && ty_recv_is_plain_array(recv)) {
    TyKind et = ty_array_elem(recv);
    *out = (arg1 == TY_UNKNOWN || arg1 == et) ? et : TY_POLY;
    return 1;
  }
  /* fetch(key, default) on a Hash: the same rule as the Array arm above,
     against the Hash's own value kind (ty_hash_val) rather than an
     element kind -- the row for this exact shape (argc==2) is still a
     TY_UNKNOWN placeholder in bop_rows (K-033), so it is answered here by
     hand instead, mirroring analyze_infer_recv.c's own Hash#fetch arm. */
  if (!strcmp(name, "fetch") && argc == 2 && ty_is_hash(recv)) {
    TyKind vt = ty_hash_val(recv);
    *out = (arg1 == TY_UNKNOWN || arg1 == vt) ? vt : TY_POLY;
    return 1;
  }
  /* dig(key) on a Hash, one key only: the same answer as `[]` (BOPR_HASH_VAL,
     the value kind, nilable on a miss) -- confirmed against CRuby, which
     raises TypeError for a second key unless the first key's value itself
     supports dig, something this per-receiver-kind table has no way to
     check, so a Hash dig with 2+ keys is deliberately left unanswered here
     (falls through, same as before this arm existed). */
  if (!strcmp(name, "dig") && argc == 1 && ty_is_hash(recv)) {
    const BuiltinOp *op = bop_find(bop_family_of(recv), "[]", 1, 0);
    TyKind r = op ? bop_result(op, recv) : TY_UNKNOWN;
    if (r != TY_UNKNOWN) { *out = r; if (row) *row = op; return 1; }
  }
  if (!strcmp(name, "dig") && argc >= 1 && ty_recv_is_plain_array(recv)) {
    /* one index is the element, two or more are poly: the Array rows state
       both, for any count of indexes */
    const BuiltinOp *op = bop_find(bop_family_of(recv), name, argc, 0);
    if (op) {
      *out = bop_result(op, recv);
      if (row) *row = op;
      return 1;
    }
  }
  /* sample(n): tells a count (arg0 == TY_INT, answers a subarray -- the
     receiver's own kind) apart from a random: keyword hash (arg0 is a
     Hash kind, answers one element) purely from arg0's own TyKind --
     confirmed empirically (--emit-types on a direct sample(random: r)):
     a KeywordHashNode literal's inferred type is a Hash kind, not TY_INT,
     so no AST-shape inspection is needed, unlike it first looked. */
  /* String#<< answers its receiver, a String whatever it appends (an
     Integer appends a codepoint): `x = (yield.instance_variable_get(:@s)
     << "?")` on a site whose receiver is a String read out of a box */
  if (!strcmp(name, "<<") && argc == 1 && recv == TY_STRING) {
    *out = TY_STRING;
    return 1;
  }
  if (!strcmp(name, "sample") && argc == 1 && ty_recv_is_plain_array(recv)) {
    *out = ty_is_hash(arg0) ? ty_array_elem(recv) : recv; return 1;
  }
  /* clamp(lo, hi): has no bop_rows row at all for Integer/Float -- its
     answer is 100% hand-written, split across two files and two separate
     receiver-specific rules (found by a fresh review after an earlier,
     wrong version of this arm claimed to mirror them "line by line" but
     missed both: an Integer receiver with a Float OR poly bound
     (analyze_infer.c's clamp arm, inside its `rt == TY_INT` block) is
     poly, not the Integer receiver this arm used to answer; a Float
     receiver with a poly bound (confirmed empirically via --emit-types,
     since analyze_infer_recv.c's own Float-receiver rule explicitly
     excludes a poly bound from its own condition and falls through
     elsewhere) is also poly, not the Float this arm used to answer).
     Either bound TY_NIL keeps the receiver's own class boxed regardless
     of receiver kind (analyze_infer_recv.c, checked for both TY_INT and
     TY_FLOAT together).

     Written as an allowlist ("both bounds match the receiver's own
     kind"), not a blocklist of the bound kinds known to force poly: a
     second review round (CodeRabbit, upstream) found the earlier
     blocklist version (poly only for FLOAT or POLY bounds) left a
     Bignum or Rational bound answering the receiver's own kind, where
     a non-constant receiver (confirmed via --emit-types -- a yield's
     receiver is never a compile-time constant, so it always takes this
     general path, never the constant-folded one a literal receiver
     can take) answers poly for ANY bound kind other than its own. */
  if (!strcmp(name, "clamp") && argc == 2 && (recv == TY_INT || recv == TY_FLOAT)) {
    if (arg0 == TY_NIL || arg1 == TY_NIL) { *out = TY_POLY; return 1; }
    *out = (arg0 == recv && arg1 == recv) ? recv : TY_POLY;
    return 1;
  }
  /* clamp(range): confirmed empirically (--emit-types on direct calls)
     that the only case answering the receiver's own kind is an Integer
     receiver with a plain (non-mixed-bound) Range; every other
     combination -- a Float receiver with ANY Range, or either receiver
     with a TY_FLOAT_RANGE or a mixed-bound Range literal -- is poly. The
     mixed-bound case needs range_has_float_bound (the Range literal's own
     left/right child types), since TY_RANGE alone does not distinguish a
     plain Int range from a mixed one. */
  if (!strcmp(name, "clamp") && argc == 1 && (recv == TY_INT || recv == TY_FLOAT) &&
      (arg0 == TY_RANGE || arg0 == TY_FLOAT_RANGE)) {
    *out = (recv == TY_INT && arg0 == TY_RANGE && !range_has_float_bound) ? TY_INT : TY_POLY;
    return 1;
  }
  /* [] with an Integer index: the element, from the row that guards the
     Integer. A Range or any other index kind is not answered here. */
  if (argc == 1 && !strcmp(name, "[]") && arg0 == TY_INT && ty_recv_is_plain_array(recv)) {
    TyKind ak[2] = { arg0, arg1 };
    const BuiltinOp *op = bop_find_arg(bop_family_of(recv), name, argc, 0, bop_arg01_kind, ak);
    TyKind r = op ? bop_result(op, recv) : TY_UNKNOWN;
    if (r == TY_UNKNOWN) return 0;
    *out = r; if (row) *row = op;
    return 1;
  }
  /* flatten's generic-fallback row below is BOPR_SELF (the receiver's own
     kind) -- right for a plain or Hash receiver (K-034), but WRONG for a
     nested array receiver (TY_INT_ARRAY_ARRAY/TY_FLOAT_ARRAY_ARRAY):
     flattening one level produces the ELEMENT kind (ty_array_elem), not
     the still-nested receiver kind. Confirmed against spinel's own direct
     (non-yield) call, which already answers mk.flatten(1) correctly where
     mk returns a nested array -- this table must not disagree with it.
     A yield's own forward inference never widens a literal
     array-of-arrays to this concrete nested kind on its own (confirmed
     empirically via --emit-types: it answers poly_array there instead),
     but a value flowing in from a method's own post-fixpoint narrowed
     return can still carry it to a yield site, so this is answered
     explicitly ahead of the generic fallback rather than trusted to it. */
  if (!strcmp(name, "flatten") && (recv == TY_INT_ARRAY_ARRAY || recv == TY_FLOAT_ARRAY_ARRAY)) {
    *out = ty_array_elem(recv);
    return 1;
  }
  /* Every name above answers from its own hand-written rule, several of
     them mode-gated (succ/sum) or needing more than the receiver's kind
     to answer (clamp). Below is a generic fallback, delegating to
     builtin_ops.c's bop_rows table (a fixed TyKind or a BOPR_* result
     derived purely from the receiver's kind, via the existing pure
     bop_find_arg/bop_result) instead of hand-writing another arm --
     closes sort!, reverse!, rotate, shuffle, first(n), last(n), take,
     drop, fetch(1-arg) and sample(0-arg) with no per-name code.

     Deliberately an ALLOWLIST (bop_result_fallback_allowed), not every
     name the table happens to answer concretely: a first version of
     this let any name through and answered `inspect` too (its own row
     has a concrete TY_STRING result), which a fresh review found
     breaking test/string_encode_arguments.rb -- the wider bop_rows
     table's "concrete result" promise is about what a DIRECT call
     answers, not about what's safe to answer per SITE across a
     yield's diverging call sites, and only the ten names below were
     ever verified for that second, stricter property. A future name
     needs the same verification (a RED test with differing-kind sites,
     confirmed GREEN) before joining the list, not just a concrete row. */
  if (bop_result_fallback_allowed(name) &&
      !bop_result_excluded_for_promote(recv, promote)) {
    /* bop_find_arg looks rows up by their exact key, and plain-array rows
       are keyed BOP_ANY_ARRAY (a family, not a real TyKind) -- a concrete
       recv (TY_INT_ARRAY, ...) must be mapped to its family first, the
       same way every other bop_rows caller (infer_array_call,
       an_bop_find's own callers) already does, or the lookup finds
       nothing for every plain-array name despite the row existing. */
    TyKind ak[2] = { arg0, arg1 };
    const BuiltinOp *op = bop_find_arg(bop_family_of(recv), name, argc,
                                        /*has_block=*/0, bop_arg01_kind, ak);
    if (op && op->result != TY_UNKNOWN) { *out = bop_result(op, recv); if (row) *row = op; return 1; }
  }
  return 0;
}
/* ty_array_of deliberately does NOT map TY_INT_ARRAY -> TY_INT_ARRAY_ARRAY, nor
   TY_FLOAT_ARRAY -> TY_FLOAT_ARRAY_ARRAY: like TY_OBJ_ARRAY, the nested types are
   produced only by the post-fixpoint narrow pass, never by forward inference (a
   forward mapping would cascade the nested type through the fixpoint and
   destabilize it). */

int (*g_ty_obj_lca)(int a, int b);
TyKind ty_unify(TyKind a, TyKind b) {
  if (a == b) return a;
  if (a == TY_UNKNOWN) return b;
  if (b == TY_UNKNOWN) return a;
  /* int values flow into bigint slots losslessly (the emitters insert
     sp_bigint_new_int at the boundary), so a bigint-promoted local that
     also sees int writes stays bigint instead of widening to poly. */
  if ((a == TY_BIGINT && b == TY_INT) || (a == TY_INT && b == TY_BIGINT)) return TY_BIGINT;
  /* A heap object reference that also sees nil stays the object type: the
     object pointer's NULL encodes nil (legacy's `ClassName?`), so a nullable
     single-class reference need not widen to poly. */
  if (a == TY_NIL && ty_is_object(b)) return b;
  if (b == TY_NIL && ty_is_object(a)) return a;
  /* A String that also sees nil stays a (nullable) String: the const char *
     NULL is nil, the same slot `&.`, an ivar and an --rbs `String?` seed
     already hand out, and every String consumer reads it as nil (#nil?,
     truth, to_s, boxing, and NoMethodError from the rest). The join used to
     widen to poly, so `v.nil? ? nil : v.upcase`, `return nil if v.nil?` and
     `t = nil; t = "y" if ...` all took the boxed slow path where `v&.upcase`
     did not, and that one rule was the largest single source of untyped
     slots in a real tree (#4567). Integer and Float hold their nil beside
     the value and follow below; bool and Symbol have no spare inhabitant and
     stay poly. */
  if (a == TY_NIL && b == TY_STRING) return b;
  if (b == TY_NIL && a == TY_STRING) return a;
  /* An Integer or a Float that also sees nil stays a (nullable) scalar: the
     slot's nil rides beside the value (sp_oint / sp_ofloat), which the
     search misses already leave there, and every consumer that can carry
     it is guarded by the #3505 marking (nullable_int on the local, the
     ivar, the return). `best = nil` followed by `best = x` in a search
     loop used to box both, and every arithmetic on the way with it; the
     Ruby definitions of the builtins wrote exactly that (matz, 2026-09-21:
     the join follows the String's). A literal element still keeps its
     container boxed, as with a String. */
  if (a == TY_NIL && (b == TY_INT || b == TY_FLOAT)) return b;
  if (b == TY_NIL && (a == TY_INT || a == TY_FLOAT)) return a;
  /* A poly array that also sees nil stays a (nullable) poly array: the
     sp_PolyArray* NULL encodes nil, and the poly-array method paths already
     NULL-guard, so a method returning `array | nil` need not widen to poly
     (which would strip every array method from the result). */
  if (a == TY_NIL && b == TY_POLY_ARRAY) return b;
  if (b == TY_NIL && a == TY_POLY_ARRAY) return a;
  /* An exception reference that also sees nil stays TY_EXCEPTION: the
     sp_Exception* NULL encodes nil ($! outside a rescue is already nil), and
     the exception method arms NULL-guard (#2739). */
  if (a == TY_NIL && b == TY_EXCEPTION) return b;
  if (b == TY_NIL && a == TY_EXCEPTION) return a;
  /* An IO handle that also sees nil stays TY_IO: sp_File* NULL is nil (the
     readiness family answers nil on timeout, and #nil? reads it), and widening
     to poly stripped every IO method from an `h = nil; h = <accept>` slot. */
  if (a == TY_NIL && b == TY_IO) return b;
  if (b == TY_NIL && a == TY_IO) return a;
  if (g_ty_obj_lca && ty_is_object(a) && ty_is_object(b)) {
    int k = g_ty_obj_lca(ty_object_class(a), ty_object_class(b));
    if (k >= 0) return ty_object(k);
  }
  return TY_POLY;
}

/* A fold passes the seed, then the previous block result. An object
   returned by the block can be a nullable element, even when it has
   the seed's class. Keep the boxed parameter and slot in agreement. */
TyKind fold_accumulator_type(TyKind seed, TyKind value) {
  if (seed == TY_NIL || value == TY_POLY || ty_is_object(value) ||
      value == TY_RATIONAL || value == TY_COMPLEX) return TY_POLY;
  if (ty_is_numeric(value) || ty_is_object(seed)) return ty_unify(seed, value);
  /* (a number's, a String's, a Symbol's or a boolean's slot cannot hold a value of another kind the block
     answers: `reduce(0) { |a, b| b > 1 }` kept true as 1, an Array did not build) */
  if (value != TY_UNKNOWN && value != TY_NIL && value != seed &&
      (ty_is_numeric(seed) || seed == TY_STRING || seed == TY_SYMBOL || seed == TY_BOOL))
    return TY_POLY;
  /* (nor an Array's or a Hash's a comparison's answer) */
  if (value == TY_BOOL && (ty_is_array(seed) || ty_is_hash(seed))) return TY_POLY;
  return seed;
}

/* Numeric operands of an arithmetic operation promote to the wider type
   (float > bigint > int). A block accumulator instead takes successive
   Ruby values, so its slot uses ty_unify. */
TyKind ty_promote_numeric(TyKind a, TyKind b) {
  if (a == b) return a;
  if (a == TY_UNKNOWN) return b;
  if (b == TY_UNKNOWN) return a;
  if (ty_is_numeric(a) && ty_is_numeric(b)) {
    if (a == TY_FLOAT || b == TY_FLOAT) return TY_FLOAT;
    return TY_BIGINT;  /* int + bigint */
  }
  return ty_unify(a, b);
}

TyKind ty_scalar_arith_result(const char *op, TyKind a, TyKind b) {
  static const TyKind wider[] = { TY_COMPLEX, TY_FLOAT, TY_RATIONAL, TY_INT };
  int n = (int)(sizeof wider / sizeof wider[0]), ia = 0, ib = 0;
  while (ia < n && wider[ia] != a) ia++;
  while (ib < n && wider[ib] != b) ib++;
  if (ia == n || ib == n) return TY_UNKNOWN;
  TyKind r = wider[ia < ib ? ia : ib];
  return r == TY_COMPLEX && sp_streq(op, "%") ? TY_UNKNOWN : r;
}

TyKind fold_seed_kind(TyKind resolved, const char *node_type) {
  if (resolved != TY_UNKNOWN) return resolved;
  if (node_type && sp_streq(node_type, "ArrayNode")) return TY_POLY_ARRAY;
  if (node_type && sp_streq(node_type, "HashNode")) return TY_POLY_POLY_HASH;
  return resolved;
}

int fold_seed_typed(TyKind seed, TyKind elem) {
  /* A seed whose class is not settled yet says nothing about the accumulator,
     and the boxed fold would be no more right than the typed one: keep what
     the typed emitters already do for it. */
  if (seed == TY_UNKNOWN) return 1;
  if (seed == elem) return 1;
  return elem == TY_FLOAT && seed == TY_INT;
}

/* A sum can return the untouched seed when empty. Keep that class as well as
   the block's values; nonnumeric accumulators use the boxed Ruby operator. */
TyKind fold_sum_type(TyKind seed, TyKind elem, int promote) {
  if (elem != TY_INT && elem != TY_FLOAT) return TY_POLY;
  if (seed == TY_POLY || seed == TY_STRING ||
      (seed != TY_INT && seed != TY_FLOAT && seed != TY_UNKNOWN &&
       !fold_seed_typed(seed, elem))) return TY_POLY;
  if (elem == TY_FLOAT && seed != TY_FLOAT) return TY_POLY;
  if (promote && elem == TY_INT && seed != TY_FLOAT) return TY_POLY;
  return seed == TY_FLOAT ? TY_FLOAT : elem;
}

TyIterShape ty_iter_shape(const char *name) {
  if (!name) return TY_ITER_NONE;
  if (is_map_alias(name)) return TY_ITER_MAP;
  if (is_select_alias(name)) return TY_ITER_SELECT;
  if (sp_streq(name, "reject")) return TY_ITER_REJECT;
  return TY_ITER_NONE;
}

/* Read off the iterator rows (builtin_ops.c iter_rows). A Hash's pair is
   handed on as its key and its value: reporting 0 for the Hash iterators
   that yield it did not mean "no block". The forwarded-callable desugar
   reads 0 as "not a context-free iterator" and declines, and declining
   left `h.map(&f)` in its &-form with no emitter to claim it: a
   NoMethodError at run time from a program that compiled. The 1-param and
   2-param callable cases are separated by the wrap_pair rule at the call
   site. The boxed-element widening (analyze_pass.c
   widen_boxed_elem_sources) asks it too, whether an Array iterator's
   first parameter is an element. A run (each_slice, each_cons) is left
   untyped: the block's parameter is typed from it as a literal block's
   is. */
int ty_block_yield(TyKind recv, const char *name, TyKind *out, int max) {
  if (!name || max < 1) return 0;
  TyKind fam = ty_is_array(recv) ? BOP_ANY_ARRAY
             : ty_is_hash(recv) ? BOP_ANY_HASH
             : recv == TY_RANGE || recv == TY_INT || recv == TY_STRING ? recv
             : TY_UNKNOWN;
  const IterRow *r = fam == TY_UNKNOWN ? NULL : iter_row(fam, name, -1, IRF_GAP_FWD);
  if (!r) return 0;
  if (r->nyield == 1 && r->yield[0] == YS_PAIR) {
    out[0] = ty_hash_key(recv);
    if (max > 1) out[1] = ty_hash_val(recv);
    return 2;
  }
  for (int k = 0; k < r->nyield && k < max; k++)
    out[k] = r->yield[k] == YS_SUB ? TY_UNKNOWN : iter_yield_kind(r, k, recv);
  return r->nyield;
}

int ty_object_protocol_kind(TyKind t) {
  switch (t) {
    case TY_FIBER: case TY_THREAD: case TY_QUEUE: case TY_MUTEX: case TY_CONDVAR:
    case TY_DIR: case TY_ADDRINFO: case TY_IO: case TY_ENUMERATOR: case TY_CURRY:
    case TY_RANDOM: case TY_OPENSTRUCT: case TY_METHOD: case TY_EXCEPTION:
    case TY_MATCHDATA:
      return 1;
    case TY_TIME: case TY_TMS: case TY_STR_RANGE:
      return 2;
    default:
      return 0;
  }
}

/* Kinds whose members may compare equal across storage (1 == 1.0, an
   IntArray against a PolyArray) share a family; a receiver against an operand
   of another family is unequal without looking. Every other kind is its own
   family. This is a coarser partition than eq_family (codegen_util.c), which
   splits ranges by element type and reports 0 for "undecidable" -- here an
   unknown kind is decidable: it is simply not equal to anything else. */
int ty_object_protocol_family(TyKind t) {
  if (ty_is_numeric(t) || t == TY_RATIONAL || t == TY_COMPLEX) return 1;
  if (t == TY_STRING) return 2;
  if (ty_is_array(t) || ty_is_obj_array(t)) return 3;
  if (ty_is_hash(t)) return 4;
  if (t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE || t == TY_TIME_RANGE || t == TY_OBJ_RANGE) return 5;
  return 100 + (int)t;
}

/* The IO family -- a File, IO or File::Stat handle and a Dir handle -- also
   takes Object#to_s and Object#<=> from the arm. Nothing else claimed them:
   the generic fallbacks emitted a "" for to_s and an int-or-nil sentinel for
   <=>, which on a File/IO handle met a slot the inference had typed poly, so
   `p f.to_s` and `f <=> f` refused to compile, and on a Dir, whose slot
   happened to be typed, answered "" and nil. The other heap handles keep
   their own to_s (Thread, Exception, Method) or are not audited here. */
static int ty_object_protocol_io(TyKind t) { return t == TY_IO || t == TY_DIR; }

/* See types.h. */
int ty_attr_store_has_op(TyKind t, const char *op, int boxed_recv) {
  if (t == TY_STRING) return op && sp_streq(op, "+");
  if (ty_is_array(t)) return !boxed_recv;
  return ty_is_nil_void_or_unknown(t) || t == TY_POLY || t == TY_BOOL || t == TY_BIGINT || ty_is_int_or_float(t);
}

int ty_object_protocol_answers(TyKind rt, TyKind at, const char *name, int argc) {
  if (!name) return 0;
  int kind = ty_object_protocol_kind(rt);
  if (argc == 0) {
    if (kind == 1)
      return is_freeze_family(name) ||
             (ty_object_protocol_io(rt) && sp_streq(name, "to_s"));
    /* a Range is always frozen; Time and Tms carry no frozen bit, so neither
       question is answered for them */
    if (kind == 2) return rt == TY_STR_RANGE && sp_streq(name, "frozen?");
    return 0;
  }
  if (argc != 1) return 0;
  if (ty_object_protocol_io(rt) && sp_streq(name, "<=>")) return 1;
  int is_equal = sp_streq(name, "equal?");
  int is_eql = sp_streq(name, "eql?");
  int is_case = sp_streq(name, "===");
  int is_eq = is_case || is_eq_or_ne(name);
  if (!is_eq && !is_eql && !is_equal) return 0;
  if (kind == 0) {
    /* the cross-family tier */
    if (!(rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_BIGINT || ty_is_array(rt))) return 0;
    if (ty_is_array(rt) && ty_is_array(at) && at != rt) return !is_equal;
    if (at == TY_POLY || at == TY_UNKNOWN || at == TY_VOID) return 0;
    if (ty_is_object(at) || ty_is_obj_array(at)) return 0;
    /* Integer#eql? a Rational, a Complex or a Float: another class, never
       eql (== compares their values) */
    if (rt == TY_BIGINT && is_eql && (at == TY_RATIONAL || at == TY_COMPLEX || at == TY_FLOAT)) return 1;
    return ty_object_protocol_family(at) != ty_object_protocol_family(rt);
  }
  /* Proc#=== (a curried one too), Method#=== and Range#=== call, invoke or
     cover: not identity */
  if (is_case && (rt == TY_METHOD || rt == TY_CURRY || rt == TY_STR_RANGE)) return 0;
  /* a by-value struct has no identity to compare; a Time is a reference */
  if (kind == 2 && is_equal && rt != TY_TIME) return 0;
  return 1;
}

/* ty_traits (types.h): generated from the functions each column names by
   spinel --dump-traits, and checked against them by --check-traits. */
const TyTraits ty_traits[TY_TRAITS_N] = {
#include "ty_traits.inc"
};
/* --int-overflow=promote holds a Rational boxed (infer_type), and a value
   rendered as one may be the box already, a big Rational's: boxed through
   sp_promote_rat_box, which boxes an sp_Rational and passes a box on. The
   rest of the row is the table's. */
int g_traits_promote = 0;
const TyTraits ty_traits_promote_rational = {
  "sp_Rational", "(sp_Rational){0}", "(sp_Rational){0}", NULL, "sp_promote_rat_box", NULL,
  "sp_promote_rat_box($e)", NULL, NULL, "(*(sp_Rational *)($e).v.p)", "(*(sp_Rational *)($e).v.p)",
  NULL, NULL, NULL, NULL, 0, 0, 1, 1, 3, 10, NULL, 0 };

/* A reference-backed builtin (IO/Fiber/Thread/Queue/Mutex/ConditionVariable/
   Enumerator/Exception/Proc/Method) is a genuinely nilable C pointer: an unset
   ivar, a `return nil` method, or a cache miss yields NULL. It must box via
   sp_box_nullable_obj so a NULL becomes SP_TAG_NIL rather than a "truthy"
   SP_TAG_OBJ wrapping NULL v.p -- which passes `unless x`/`if x`, misreads as
   non-nil (a wrong `nil?`), then segfaults on the first field/method read.
   Value-type builtins (Range/Time/Complex/Rational, boxed as a by-value copy)
   and non-pointer scalars are deliberately excluded -- they are never NULL. */
const char *ty_nullable_builtin_id(TyKind t) {
  /* a reference-backed builtin's box id is its ty_traits row's box_id:
     IO, Fiber, Thread, Queue, Mutex, ConditionVariable,
     Enumerator, Exception, Proc, Method, Dir, Addrinfo, Socket::Option,
     OpenStruct, MatchData, Regexp (#3950), Proc#curry, Random and ARGF.
     Process::Tms is a VALUE type boxed by heap copy (sp_box_tms), never as
     a nullable pointer (#3132). */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->box_id : NULL;
}

/* The types whose C value is a pointer with NULL for nil: an ivar no
   constructor assigns, a `return nil` method, a miss. A method nil answers
   differently (class, to_s, == nil) has to test for it. */
int ty_null_is_nil(TyKind t) {
  /* a builtin kind's ty_traits row says; an object array is a
     pointer array, NULL for nil */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->null_is_nil : ty_is_obj_array(t);
}

/* emit_boxed's box functions: a value boxed as it is (ty_box_fn), and one
   whose slot can hold its nil (ty_box_nil_fn). NULL: no function box. */
const char *ty_box_fn(TyKind t) {
  const TyTraits *tr = ty_traits_of(t);   /* the box column */
  return tr ? tr->box : NULL;
}
const char *ty_box_nil_fn(TyKind t) {
  const TyTraits *tr = ty_traits_of(t);   /* the box_nil column */
  return tr ? tr->box_nil : NULL;
}

/* emit_poly_rhs_coerced's conversion of a boxed value into a scalar or a
   String slot (a String slot takes sp_poly_arg_str instead where the
   program defines a #to_str); NULL for any other slot */
const char *poly_rhs_unbox_fn(TyKind slot) {
  const TyTraits *tr = ty_traits_of(slot);   /* the unbox_rhs column */
  return tr ? tr->unbox_rhs : NULL;
}

/* emit_typed_sink_text's conversion of a boxed value into a typed element */
const char *poly_sink_unbox_fn(TyKind slot) {
  const TyTraits *tr = ty_traits_of(slot);   /* the unbox_sink column */
  return tr ? tr->unbox_sink : NULL;
}

/* The unresolved-call token's conversion into a typed slot (a printf
   format of the token's text), or NULL for emit_unbox_text's */
const char *token_unbox_fmt(TyKind target) {
  const TyTraits *tr = ty_traits_of(target);   /* the unbox_token column */
  return tr ? tr->unbox_token : NULL;
}

const char *c_type_name(TyKind t) {
  /* a builtin kind's C type is its ty_traits row's; an object
     array is the pointer array, a user object has none here */
  if (ty_is_obj_array(t)) return "sp_PtrArray *";
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->ctype : NULL;
}

const char *default_value(TyKind t) {
  /* a builtin kind's zero is its ty_traits row's; a Hash, a user
     object and an object array are pointers, NULL */
  const TyTraits *tr = ty_traits_of(t);
  if (tr) return tr->zero;
  return (ty_is_hash(t) || ty_is_object(t) || ty_is_obj_array(t)) ? "NULL" : "0";
}

/* The dead value closing a `({ ...; sp_raise_cls(...); V; })` arm. The raise
   never returns, so V only has to type-check in the slot: an UNKNOWN result
   flows as poly (default_value's "0" would not assign to sp_RbVal), and a
   Range wants its brace form. */
const char *raise_tail_value(TyKind t) {
  /* a builtin kind's ty_traits row's zero_tail: its zero, and a
     boxed nil for an untyped value; a user object's zero otherwise */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->zero_tail : default_value(t);
}

/* The C representation of Ruby `nil` for a concretely-typed slot (vs
   default_value's zero-value): a fresh block-local starts nil, and several
   types have a nil of their own (NULL string, the oint's flag for a number,
   (sp_sym)-1). Types with none fall back to the zero value. */
const char *nil_value(TyKind t) {
  /* a builtin kind's nil is its ty_traits row's: a String, an
     Integer, a Float and a boxed value have one; any other kind, none */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->nil : NULL;
}

/* Heap-managed types need a GC root for their local slot. */
int needs_root(TyKind t) {
  /* a builtin kind's slot is a GC root when its ty_traits row says so;
     a user object and an object array always are */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->needs_root : (ty_is_object(t) || ty_is_obj_array(t));
}

const char *hash_box_cls(TyKind t) {
  /* a Hash variant's boxed class id is its ty_traits row's */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->hash_id : NULL;
}

int oint_kind(TyKind t) { return ty_is_int_or_float(t); }

/* Proc args + return ride the sp_int slot of sp_proc_call. A value that fits
   an sp_int directly (int/bool/symbol/nil) needs no conversion; a heap pointer
   (string/array/hash/object) is laundered through (sp_int)(uintptr_t). Other
   shapes (float, poly, range, time) don't fit the slot and defer. */
int proc_slot_is_direct(TyKind t) { return t == TY_INT || t == TY_BOOL || t == TY_SYMBOL || t == TY_NIL || t == TY_UNKNOWN; }

/* Every kind whose C representation is a bare `T *`. The runtime handles
   were missing, so a Mutex (or an IO, a Thread, a Queue, ...) yielded to a
   block through the proc ABI went into the sp_int slot uncast and came
   back out as a pointer without a cast either -- the generated C did not
   compile (#3383). Kept in step with c_type_name; sp_RbVal (poly) and
   sp_Class are structs, not pointers, and stay out. */
int proc_slot_is_ptr(TyKind t) {
  switch (t) {
    case TY_STRING: case TY_BIGINT: case TY_MATCHDATA:
    case TY_EXCEPTION: case TY_CURRY: case TY_FIBER: case TY_THREAD:
    case TY_QUEUE: case TY_MUTEX: case TY_CONDVAR: case TY_RANDOM:
    case TY_DIR: case TY_ADDRINFO: case TY_SOCKOPT: case TY_OPENSTRUCT:
    case TY_METHOD: case TY_IO: case TY_ARGF: case TY_ENUMERATOR:
    case TY_REGEX: case TY_TIME:   /* a Time is a heap reference */
    case TY_TIME_RANGE: case TY_OBJ_RANGE:
      return 1;
    default: break;
  }
  /* A narrowed object array (sp_PtrArray of unboxed sp_X*) is as much a heap
     pointer as any other array; leaving it out refused a stored block that
     captured an array holding instances of exactly one user class, while the
     same array holding two classes -- which never narrows -- compiled (#3908). */
  return ty_is_array(t) || ty_is_obj_array(t) || ty_is_hash(t) || ty_is_object(t);
}

/* Types that ride a cell of their own C struct instead of laundering through
   the sp_int slot: a small by-value struct. Float and poly keep hand-written
   arms (their reset values and their scans differ); these share one shape, so
   they share one arm rather than a fourth copy in each of the three cell
   prologues. #3995 gave a captured class its cell but stopped at TY_CLASS,
   leaving Range / Rational / Complex on the "non-integer capture" reject, and
   that fix stopped short of Time, Process::Tms and a String range, so
   `t = Time.at(0); proc { t.to_i }` was still refused. Every by-value builtin
   (ty_is_struct_valued) is here. */
const char *cell_value_struct(TyKind t) {
  switch (t) {
    case TY_CLASS:       return "sp_Class";
    case TY_RANGE:       return "sp_Range";
    case TY_FLOAT_RANGE: return "sp_FloatRange";
    case TY_STR_RANGE:   return "sp_StrRange";
    case TY_TMS:         return "sp_Tms";
    case TY_RATIONAL:    return "sp_Rational";
    case TY_COMPLEX:     return "sp_Complex";
    default: break;
  }
  return NULL;
}

int str_in(const char *s, const char *const *set) {
  if (!s) return 0;
  for (int i = 0; set[i]; i++) if (sp_streq(s, set[i])) return 1;
  return 0;
}

/* A builtin value's type, which lays out no instance variables: a String,
   a number, true, false, nil, a Symbol, a Range (of any endpoints), a Random,
   an Array or a Hash. */
int ty_builtin_ivar_less(TyKind t) {
  return t == TY_STRING || t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_NIL ||
         t == TY_SYMBOL || t == TY_BIGINT || t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE ||
         t == TY_TIME_RANGE || t == TY_OBJ_RANGE || t == TY_RANDOM || t == TY_PROC || t == TY_CURRY ||
         ty_is_array(t) || ty_is_hash(t);
}

/* Of those, the values whose identity Spinel keeps, so the runtime's map can
   hold their ivars (sp_bivar_*): an Array, a Hash, a Random. An exception
   is keyed too, though it is no ivar-less builtin: one of the program's
   exception classes keeps its ivars in its own layout, so the reflection on
   it dispatches by the runtime class (emit_exc_ivar_call), and only a copy
   of it reads this predicate. */
int ty_bivar_keyed(TyKind t) {
  return t == TY_RANDOM || t == TY_EXCEPTION || t == TY_STRING || t == TY_PROC || t == TY_CURRY || ty_is_array(t) || ty_is_hash(t);
}

int is_scalar_ret(TyKind t) {
  /* a builtin kind's ty_traits row says (types.c); a user object and an
     object array are pointers a method can return */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->scalar_ret : (ty_is_object(t) || ty_is_obj_array(t));
}

void *sp_xmalloc(size_t n) {
  void *p = malloc(n ? n : 1);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return p;
}

void *sp_xcalloc(size_t n, size_t sz) {
  void *p = (n == 0 || sz == 0) ? calloc(1, 1) : calloc(n, sz);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return p;
}

void *sp_xrealloc(void *ptr, size_t n) {
  void *p = realloc(ptr, n ? n : 1);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return p;
}

char *sp_xstrdup(const char *s) {
  size_t len = strlen(s) + 1;
  char *p = malloc(len);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  memcpy(p, s, len);
  return p;
}

void sp_name_drop(SpName *n) {
  free(n->heap);
  n->heap = NULL;
}

const char *sp_namef(SpName *n, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vsnprintf(n->sb, sizeof n->sb, fmt, ap);
  va_end(ap);
  /* (the previous heap copy goes last: an argument may be it) */
  char *old = n->heap;
  n->heap = NULL;
  if (r < 0) n->sb[0] = '\0';
  else if ((size_t)r >= sizeof n->sb) {
    n->heap = sp_xmalloc((size_t)r + 1);
    va_start(ap, fmt);
    vsnprintf(n->heap, (size_t)r + 1, fmt, ap);
    va_end(ap);
  }
  free(old);
  return n->heap ? n->heap : n->sb;
}

const char *sp_namecat(SpName *n, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  const char *cur = sp_name_str(n);
  if (r <= 0) return cur;
  /* (formatted apart first: an argument may be the text being appended to) */
  char *add = sp_xmalloc((size_t)r + 1);
  va_start(ap, fmt);
  vsnprintf(add, (size_t)r + 1, fmt, ap);
  va_end(ap);
  size_t have = strlen(cur), need = have + (size_t)r + 1;
  if (!n->heap && need <= sizeof n->sb) memcpy(n->sb + have, add, (size_t)r + 1);
  else {
    char *h = sp_xmalloc(need);
    memcpy(h, cur, have);
    memcpy(h + have, add, (size_t)r + 1);
    free(n->heap);
    n->heap = h;
  }
  free(add);
  return sp_name_str(n);
}

/* The one copy of a name, kept for the run (a mangled name too long for
   the static buffer its maker returns otherwise) */
const char *sp_name_keep(const char *s) {
  static char **tab; static size_t cap, n;
  if (n * 2 >= cap) {
    size_t ncap = cap ? cap * 2 : 64;
    char **nt = sp_xcalloc(ncap, sizeof *nt);
    for (size_t i = 0; i < cap; i++) {
      if (!tab[i]) continue;
      size_t h = 5381;
      for (const char *p = tab[i]; *p; p++) h = h * 33 + (unsigned char)*p;
      size_t j = h & (ncap - 1);
      while (nt[j]) j = (j + 1) & (ncap - 1);
      nt[j] = tab[i];
    }
    free(tab); tab = nt; cap = ncap;
  }
  size_t h = 5381;
  for (const char *p = s; *p; p++) h = h * 33 + (unsigned char)*p;
  size_t j = h & (cap - 1);
  while (tab[j]) {
    if (strcmp(tab[j], s) == 0) return tab[j];
    j = (j + 1) & (cap - 1);
  }
  tab[j] = sp_xstrdup(s);
  n++;
  return tab[j];
}

void *sp_vec_grow(void *ptr, int *cap, int need, int init, size_t elem_sz) {
  int nc = *cap > 0 ? *cap : (init > 0 ? init : 8);
  while (nc < need) nc = nc <= INT_MAX / 2 ? nc * 2 : need;
  if (elem_sz > 0 && (size_t)nc > SIZE_MAX / elem_sz) {
    fprintf(stderr, "spinel: out of memory\n");
    exit(1);
  }
  void *p = sp_xrealloc(ptr, (size_t)nc * elem_sz);
  *cap = nc;
  return p;
}

/* Kinds whose C representation is a struct passed BY VALUE (see c_type_name).
   A struct never implicitly converts to or from anything else in C, so a
   parameter and an argument that disagree here can never be the same call --
   unlike the numeric scalars, where int-into-float is an ordinary conversion. */
int ty_is_struct_valued(TyKind t) {
  /* a builtin kind's ty_traits row says (types.c); a user object's
     by-value class is asked of the class (comp_ty_value_obj) */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->struct_valued : 0;
}
