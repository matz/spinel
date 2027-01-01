/* Compile-time values: what Ruby code the compiler runs ahead of time
 * computes -- a class body's macro call, a loop over a constant table, as
 * the analysis runs them (ct_eval.c) -- and the operations on them
 * the evaluators share. nil, true, false, an Integer within 64 bits, a
 * String, a Symbol, and an Array of these.
 *
 * Nothing here reads a tree: each evaluator walks its own (Prism's nodes, or
 * the node table's) and computes with these. An operation answers 0 where it
 * does not know CRuby's answer for certain (a Bignum, a non-ASCII case
 * mapping, a pattern past the few it follows), and the caller then leaves
 * the code to run when the program does. */
#ifndef SPINEL_CT_VALUE_H
#define SPINEL_CT_VALUE_H

#include <stddef.h>

typedef enum { MV_UNDEF = 0, MV_NIL, MV_TRUE, MV_FALSE, MV_INT, MV_STR, MV_SYM, MV_ARR, MV_HASH, MV_REF, MV_FLT } MvKind;

/* MV_REF: an object whose value is not known, only where it is: node i,
   a read the code that made it marks `ct_ref` because it answers that one
   object wherever the class body's code reads it (the place of a constant
   table an unrolled loop hands on, `T[1][2][:default]`). A value may hold
   it, and a node written for the value reads it again there; an operation
   that would look at it answers 0 (mv_call), and so does a test of it.
   i below 0: the object hidden local -i holds (CtVal.tmp). */

/* MV_FLT: a Float, as its literal's text (s): handed on and stored, tested for truth and against nil. No arithmetic,
   no comparison and no text is made of one: an operation that would look at it answers 0. */

/* A String is an object with an identity. frozen: the object is frozen (an
   Array's or Hash's too, after `freeze`: spelled so when written anew).
   lit: a literal of the program made it -- frozen, it is the literal of its
   bytes, the one object every such literal is; unfrozen, it is an object
   the program holds (a table's element). A String an operation answers is a
   new object, unfrozen and not a literal's; one that answers an object it
   holds (String#to_s, Array#first) answers that object. An Array's identity
   is its storage (a); each Array literal run makes a new one. A Hash holds
   its n pairs in a as 2n values, each key before its value, in insertion
   order; its identity is its storage too. */
typedef struct Mv { MvKind k; long long i; char *s; size_t slen; struct Mv *a; int n; int frozen, lit; } Mv;

/* a growing NUL-terminated text */
typedef struct MvBuf { char *p; size_t len, cap; } MvBuf;

void mvb_putn(MvBuf *b, const char *s, size_t n);
void mvb_puts(MvBuf *b, const char *s);

Mv mv_nil(void);
Mv mv_undef(void);
Mv mv_str(const char *s, size_t n, MvKind k);   /* a String or Symbol of those bytes */
int mv_truthy(Mv v);
int mv_eq(Mv a, Mv b);
/* the value Hash h holds for key, 1 when it holds the key */
int mv_hash_get(Mv h, Mv key, Mv *out);
/* a Hash of n pairs with room for them (keys and values unset) */
Mv mv_hash(int n);
/* do a and b share an Array or Hash: one is the other, holds the other, or
   both hold one (0 for a scalar) */
int mv_shares(Mv a, Mv b);
/* does Array or Hash v hold an Array, a Hash or an MV_REF (0 for a scalar) */
int mv_holds_container(Mv v);
/* does Array or Hash v hold an object the program can change: an Array, a
   Hash, a String not frozen, or an MV_REF (0 for a scalar) */
int mv_holds_mutable(Mv v);
/* is v a Float, or an Array or Hash that holds one */
int mv_holds_float(Mv v);
/* is v an MV_REF, or an Array or Hash that holds one */
int mv_holds_ref(Mv v);

/* `s` spells a Symbol that needs no quotes (`:name`, `:name?`) */
int mv_sym_plain(const char *s);
/* every byte of `s` is ASCII */
int mv_ascii(const char *s);

void mv_to_s(Mv v, MvBuf *b);
/* `s` as a double-quoted Ruby literal that reads back as the same bytes */
/* v as Ruby source that reads back as v */
void mv_inspect(Mv v, MvBuf *b);
/* does mv_inspect spell v exactly as CRuby's inspect does? */
int mv_inspect_exact(Mv v);

/* ---- the patterns gsub / sub follow: plain text, one character class or
   escaped character with an optional `+`, or a run of literal characters --
   matched over ASCII bytes, as CRuby's engine matches them there */
typedef struct { int lit; char set[256]; int plus; const char *text; size_t tn; } MvPat;

/* the pattern a regexp literal's source [p, e) spells, 1 when it is one of
   those (`pt` points into the source) */
int mv_pat_regexp(const char *p, const char *e, MvPat *pt);
/* the length of a match of pt at s (0: none) */

/* ---- the methods an evaluator runs on a value, each answering as CRuby
   does or 0 (not known here) */
/* r.gsub(pt, rep) (all) or r.sub(pt, rep): an ASCII String receiver, and a
   replacement without a backslash (which would name a group) */
int mv_sub(Mv r, const MvPat *pt, const char *rep, int all, Mv *out);
/* r.name with no argument (argc 0) or with a0 (argc 1): nil?, !, to_s,
   to_sym, inspect, downcase / upcase / capitalize, compact, reverse,
   size / length, first / last, join, the Integer and String comparisons,
   Integer arithmetic, == / !=, String and Array +, Array#[], Array's
   flatten, uniq, sort, zip, take / drop and set operations, Hash's merge,
   except and slice of one key, start_with? and its kin, String's delete,
   chomp, strip and split, dup, index. On an Array
   or Hash that holds an MV_REF only the readers that answer it, or answer
   without looking at it ([], fetch, a Hash's key?, size, empty?, keys,
   values, first, last), and with one as the argument none */
int mv_call(const char *name, Mv r, int argc, Mv a0, Mv *out);
/* a number below MV_CALL_NAMES for each method name mv_call and mv_sub run, -1 for another name */
enum { MV_CALL_NAMES = 128 };
int mv_call_index(const char *name, size_t len);

#endif
