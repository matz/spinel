#ifndef SP_RANGE_H
#define SP_RANGE_H
/* sp_range.h -- Range value-type helpers (see sp_types.h for sp_Range).
 *
 * sp_range_new / _to_ia are called from optcarrot's hot path (range
 * literals / iteration), so they stay `static inline` here -- each
 * generated TU still compiles its own copy, identical to when they lived
 * directly in spinel_rt.h. sp_range_new_step / _eq are trivial
 * single-expression constructors; marking them inline too is effectively a
 * no-op (GCC already inlines such leaf functions at -O2) and keeps the
 * whole small cluster together instead of splitting by a usage-count
 * threshold that could drift under future edits.
 *
 * sp_range_include / sp_range_str see 0 optcarrot uses and have never been
 * inline, so their bodies compile once into libspinel_rt.a (lib/sp_cold.c).
 */
#include "sp_types.h"   /* sp_Range */
#include "sp_array.h"   /* sp_IntArray_from_range / _from_range_step */

/* An Integer against a Float, compared exactly as CRuby does (#7505):
   -1, 0 or 1, or 2 when the Float is NaN. Converting the Integer to a double
   is exact only up to 2^53; above it 2**53 + 1 and 2.0**53 compared equal.
   The double comparison decides every case it can; an apparent tie with an
   Integer past 2^53 is settled on the integers, where the Float is integral. */
static SP_INLINE int sp_int_flt_cmp(sp_int i, sp_float d) {
  if (d != d) return 2;
  double di = (double)i;
  if (di < d) return -1;
  if (di > d) return 1;
  if (i >= -9007199254740992LL && i <= 9007199254740992LL) return 0;
  if (d >= 9223372036854775808.0) return -1;
  if (d < -9223372036854775808.0) return 1;
  long long t = (long long)d;
  return ((long long)i > t) - ((long long)i < t);
}

/* Boxed copy/freeze operations stay out of the generated translation unit. */
sp_RbVal sp_range_dup(sp_RbVal v, int keep_frozen);
void sp_range_freeze(sp_RbVal v);
sp_bool sp_range_frozen(sp_RbVal v);

static inline sp_Range sp_range_new(sp_int f,sp_int l,sp_int e){sp_Range r;r.first=f;r.last=l;r.excl=e;r.step=0;r.fend=0.0;r.fe=0;r.unfrozen=0;r.nobeg=0;r.noend=0;return r;}
static inline sp_Range sp_range_new_step(sp_int f,sp_int l,sp_int e,sp_int s){sp_Range r;r.first=f;r.last=l;r.excl=e;r.step=s;r.fend=0.0;r.fe=0;r.unfrozen=0;r.nobeg=0;r.noend=0;return r;}
/* a Range whose sides may be absent (`..5`, `1..`, `nil..nil`): a nil bound is
   an open side, stored as the extreme and flagged */
static inline sp_Range sp_range_new_o(sp_oint f,sp_oint l,sp_int e){sp_Range r=sp_range_new(f.nil?SP_RANGE_NO_BEGIN:f.v,l.nil?SP_RANGE_NO_END:l.v,e);r.nobeg=f.nil;r.noend=l.nil;return r;}
/* Range#sum needs each unless both endpoints are Integers. */
static inline int sp_range_sum_walk(sp_Range r){return r.nobeg || r.noend || r.fe;}
/* the bounds as nullable Integers (nil for an open side) */
static inline sp_oint sp_range_begin_o(sp_Range r){return r.nobeg?sp_oint_nil():sp_oint_of(r.first);}
static inline sp_oint sp_range_end_o(sp_Range r){return r.noend?sp_oint_nil():sp_oint_of(r.last);}
/* An Integer begin with a Float end. A finite end bounds the walk at
   floor(end), or end - 1 for an excluded integral end. Positive infinity
   sets noend for the walk. In both cases fe and fend retain the original
   endpoint for the readers (sp_types.h). */
sp_Range sp_range_new_fend(sp_int f, sp_float e, sp_int x);
static inline sp_Range sp_range_new_fend_o(sp_oint f, sp_float e, sp_int x) {
  if (f.nil && e != e) {
    sp_Range r = sp_range_new(SP_RANGE_NO_BEGIN, SP_RANGE_NO_BEGIN, 1);
    r.fend = e; r.fe = x ? 2 : 1; r.nobeg = 1;
    return r;
  }
  sp_Range r = sp_range_new_fend(f.nil ? SP_RANGE_NO_BEGIN : f.v, e, x);
  r.nobeg = f.nil;
  return r;
}
/* A use that answers in Integers what CRuby answers with the Float end
   (bsearch, step, rand, a clamp to the end): say so for such a Range. */
void sp_range_fend_unsupported(const char *m);
static inline void sp_range_int_only(sp_Range r, const char *m){if(r.fe)sp_range_fend_unsupported(m);}
/* A Range used as an index span (Array#[], String#[], fill, byteslice, ...):
   CRuby converts each end with to_int, so a Float end truncates toward zero
   and keeps its exclusivity -- a[1...2.5] is a[1...2], a[0..-2.5] a[0..-2] --
   where the walk bounds floor it and fold the exclusivity in. */
static inline sp_Range sp_range_ix(sp_Range r){
  if(!r.fe)return r;
  sp_Range x=sp_range_new(r.first,sp_float_arg_i(r.fend),r.fe==2);
  x.nobeg=r.nobeg;
  return x;
}
/* ...and a Float Range as one: each written end through to_int, an absent
   one left open -- a[1.5..2] is a[1..2], an infinite end a RangeError */
static inline sp_Range sp_frange_ix(sp_FloatRange f){
  sp_oint b=(f.omitted&SP_FRANGE_NO_BEGIN)?sp_oint_nil():sp_oint_of((f.omitted&SP_FRANGE_INT_BEGIN)?f.int_first:sp_float_arg_i(f.first));
  sp_oint e=(f.omitted&SP_FRANGE_NO_END)?sp_oint_nil():sp_oint_of((f.omitted&SP_FRANGE_INT_END)?f.int_last:sp_float_arg_i(f.last));
  return sp_range_new_o(b,e,f.excl);
}
/* values_at reads [beg, end) without clipping to the sequence length.
   As in rb_range_component_beg_len, LONG_MAX is already the largest
   exclusive stop. The caller reports an invalid start with the original key. */
static inline int sp_range_values_at_span(sp_Range r, sp_int len, sp_int *beg, sp_int *end) {
  sp_int b = r.nobeg ? 0 : r.first, e = r.noend ? len : r.last;
  if (b < 0) b += len;
  if (e < 0) e += len;
  if (!r.noend && !r.excl && e < INTPTR_MAX) e++;
  *beg = b;
  *end = e;
  return b >= 0;
}
/* The end as a number for comparisons, and whether it was excluded as written. */
static inline sp_float sp_range_end_num(sp_Range r){return r.fe?r.fend:(sp_float)r.last;}
static inline sp_bool sp_range_excl_end(sp_Range r){return r.fe?r.fe==2:r.excl!=0;}
/* The Integer range as the Float range CRuby's ruby_float_step walks when a
   step is a Float or the end is one (1..2.5, 1..-Float::INFINITY): an end
   past the word is kept as written, where first / last / excl hold only
   the bounds of a walk up. An open side stays open. */
static inline sp_FloatRange sp_range_frange(sp_Range r){
  sp_FloatRange f={0};
  f.first=(sp_float)r.first; f.excl=sp_range_excl_end(r);
  f.last=r.fe?r.fend:r.noend?HUGE_VAL:(sp_float)r.last;
  f.omitted=(r.nobeg?SP_FRANGE_NO_BEGIN:0)|(r.noend&&!r.fe?SP_FRANGE_NO_END:0);
  return f;}
/* The effective stride: a literal `a..b` range stores 0, which iterates by +1. */
static inline sp_int sp_range_step(sp_Range r){return r.step==0?1:r.step;}
/* Whether the range enumerates nothing in its step's direction, and if not,
   the distance from its first element to the last value it may reach (its end,
   less one when excluded) and the stride, both in unsigned: exact for a
   non-empty range however far apart its ends, where the signed difference of
   two far ends (a range wider than 2**63) overflowed. */
static inline sp_bool sp_range_none(sp_Range r, sp_int s){
  if(r.noend&&s>0)return 0;
  return s>0?(r.last<r.first||(r.excl&&r.last==r.first)):(r.last>r.first||(r.excl&&r.last==r.first));
}
/* Inclusive walk limit for a non-empty Range (avoids INTPTR_MIN - 1 /
   INTPTR_MAX + 1 signed overflow when callers guard with !sp_range_none). */
static inline sp_int sp_range_walk_lim(sp_Range r, sp_int s){
  if(r.noend&&s>0)return INTPTR_MAX;
  if(!r.excl)return r.last;
  if(s>0)return r.last==INTPTR_MIN?INTPTR_MIN:r.last-1;
  return r.last==INTPTR_MAX?INTPTR_MAX:r.last+1;
}
static inline uintptr_t sp_range_span(sp_Range r, sp_int s){
  return s>0?(uintptr_t)r.last-(uintptr_t)r.first-(r.excl?1:0):(uintptr_t)r.first-(uintptr_t)r.last-(r.excl?1:0);
}
static inline uintptr_t sp_range_ustep(sp_int s){return s>0?(uintptr_t)s:(uintptr_t)0-(uintptr_t)s;}
/* Whether a walk from first by s (not 0) up to last, or short of it when
   excl, yields no value (_none); for one that does, the number of values
   it yields less one, which the word always holds (_q) */
static inline sp_bool sp_range_walk_none(sp_int first, sp_int last, int excl, sp_int s){
  return s>0?(last<first||(excl&&last==first)):(last>first||(excl&&last==first));
}
static inline uintptr_t sp_range_walk_q(sp_int first, sp_int last, int excl, sp_int s){
  return ((s>0?(uintptr_t)last-(uintptr_t)first:(uintptr_t)first-(uintptr_t)last)-(excl?1:0))/sp_range_ustep(s);
}
/* Number of values such a walk yields (0 for none). A count past
   INTPTR_MAX (2**63-1 on a 64-bit word) saturates there. A counted walk (emit_int_count_walk_head) runs its
   counter from sp_range_walk_from up to short of it, a pass per value. */
static inline sp_int sp_range_walk_count(sp_int first, sp_int last, int excl, sp_int s){
  if(sp_range_walk_none(first,last,excl,s))return 0;
  uintptr_t q=sp_range_walk_q(first,last,excl,s);
  return q>=(uintptr_t)INTPTR_MAX?INTPTR_MAX:(sp_int)q+1;
}
/* ...and where that counter starts: 0, unless the walk has more passes than
   the count holds. With a 64-bit word such a walk would take centuries to
   reach the passes it left out; with a 32-bit one 2**31 passes take seconds,
   so the counter starts below 0, as far as the passes past the count (a
   walk of all 2**32 values still leaves out its last: the counter's word
   holds one count fewer). */
static inline sp_int sp_range_walk_from(sp_int first, sp_int last, int excl, sp_int s){
#if UINTPTR_MAX > 0xFFFFFFFFu
  (void)first; (void)last; (void)excl; (void)s;
  return 0;
#else
  if(sp_range_walk_none(first,last,excl,s))return 0;
  uintptr_t q=sp_range_walk_q(first,last,excl,s);
  if(q<(uintptr_t)INTPTR_MAX)return 0;
  return q==UINTPTR_MAX?INTPTR_MIN:(sp_int)((uintptr_t)INTPTR_MAX-1-q);
#endif
}
/* Number of elements the range enumerates (0 for an empty one), honoring step.
   A count past 2**63-1 saturates there. */
static inline sp_int sp_range_count(sp_Range r){
  return sp_range_walk_count(r.first,r.last,r.excl,sp_range_step(r));
}
/* ...and the counter's start for a counted walk of it (sp_range_walk_from) */
static inline sp_int sp_range_count_from(sp_Range r){
  return sp_range_walk_from(r.first,r.last,r.excl,sp_range_step(r));
}
/* The end a Range's step(s) walks to, and whether it stops short of it. An
   endless Range (an Integer end that held nil) has the word's top for its
   end, which a walk down from its begin never reaches: stepping down it
   walks to the word's bottom, as the guarded walk does. */
static inline sp_int sp_range_step_last(sp_Range r, sp_int s){return r.noend&&s<0?INTPTR_MIN:r.last;}
static inline int sp_range_step_excl(sp_Range r, sp_int s){return r.noend&&s<0?0:(int)r.excl;}
/* ...and as an Integer answer (Range#size, #count): a count past 2**63-1
   is the overflow of an Integer result, a RangeError, where the saturated
   count was a wrong answer. A Bignum answer is sp_range_count_v's. */
static inline sp_int sp_range_count_ck(sp_Range r, const char *m){
  sp_int s=sp_range_step(r);
  if(sp_range_none(r,s))return 0;
  uintptr_t q=sp_range_span(r,s)/sp_range_ustep(s);
  if(q>=(uintptr_t)INTPTR_MAX)sp_raise_cls("RangeError",strcmp(m,"size")==0?"integer overflow in Range#size":"integer overflow in Range#count");
  return (sp_int)q+1;
}
/* The width of Integer#[lo..last]'s bit field, as sp_int_bit_range reads it:
   last - lo + 1 bits (one fewer for an exclusive end); every bit from lo up
   (-1) for an endless range or one whose end is below lo, as CRuby reads
   `n[5..2]`. Taken in unsigned and capped at 64, the most a word holds, so a
   far end does not overflow. */
static inline sp_int sp_range_bit_width(sp_Range r, sp_int lo){
  if(r.noend||r.last<lo)return -1;
  uintptr_t d=(uintptr_t)r.last-(uintptr_t)lo;
  return d>=64?64:(sp_int)d+(r.excl?0:1);
}
/* An open Integer Range cannot become an Array: CRuby's to_a raises
   (endless first) where a walk from the sentinel would hang or answer []. */
static inline void sp_range_to_a_check(sp_Range r){
  if(r.noend)sp_raise_cls("RangeError","cannot convert endless range to an array");
  if(r.nobeg)sp_raise_cls("TypeError","can't iterate from NilClass");
}
/* Materialize the range into an int array (ascending or descending per step).
   The +1 stride (every literal `a..b` range) keeps the tight from_range loop; a
   real step only appears for downto / explicit step, so it pays the general
   path only then. */
static inline sp_IntArray *sp_range_to_ia(sp_Range r){
  sp_range_to_a_check(r);
  sp_int s=sp_range_step(r);
  if(s==1){
    /* `a...-2**63` holds nothing: its last element would be below sp_int */
    if(r.excl&&r.last==INTPTR_MIN)return sp_IntArray_new();
    return sp_IntArray_from_range(r.first,r.last-r.excl);
  }
  return sp_IntArray_from_range_step(r.first,r.last,s,r.excl);
}
/* A walk that gathers from the Range itself (map, select, reject), so that an endless one runs until its block leaves:
   the number of passes, the member of pass i, the room to make for the results ahead of it, and the end of an endless
   walk, whose next member the word does not hold. */
static inline sp_int sp_range_gather_count(sp_Range r){
  if(r.nobeg)sp_raise_cls("TypeError","can't iterate from NilClass");
  if(r.noend)r.excl=0;   /* (its last is the word's top, which `(n...)` walks too) */
  return sp_range_count(r);
}
/* ...the counter's start (sp_range_count_from: 0 but for a walk of more passes than a 32-bit word counts) */
static inline sp_int sp_range_gather_from(sp_Range r){
  if(r.noend)r.excl=0;
  return sp_range_count_from(r);
}
static inline sp_int sp_range_gather_at(sp_Range r, sp_int i){
  return (sp_int)((uintptr_t)r.first+((uintptr_t)i-(uintptr_t)sp_range_gather_from(r))*(uintptr_t)sp_range_step(r));
}
static inline sp_int sp_range_gather_room(sp_Range r, sp_int n){return r.noend?0:n>65536?65536:n;}
static inline void sp_range_gather_end(sp_Range r, const char *m){
  if(r.noend)sp_raise_cls("RangeError",sp_sprintf("integer overflow in Range#%s",m));
}
/* Range#first(n) of an Integer Range, n checked: the first n elements, or
   all of them when it has fewer. An endless range walked past 2**63 - 1
   reaches an Integer the word does not hold, a RangeError (as an
   overflowing Integer result is in the default mode), where the walk
   stopped at its sentinel end and answered fewer. */
/* first(n) allocates its n first, as CRuby's rb_ary_new_capa does: a count
   past what an Array can hold is an ArgumentError however few the range
   has (a negative one each caller raises itself, before its other checks) */
static inline void sp_range_first_n_capa(sp_int n){
  if(n>SP_ARY_MAX_SIZE)sp_ary_size_too_big();
}
/* first(n) rejects a beginless receiver before converting the count,
   even when Ruby code supplies the walk. */
static inline void sp_range_first_check(sp_Range r){
  if(r.nobeg)sp_raise_cls("RangeError","cannot get the first element of beginless range");
}
static inline sp_int sp_range_first_count(sp_int n){
  if(n<0)sp_raise_cls("ArgumentError","negative array size (or size too big)");
  sp_range_first_n_capa(n);
  return n;
}
static inline sp_IntArray *sp_range_first_n(sp_Range r, sp_int n){
  sp_range_first_n_capa(n);
  sp_int s=sp_range_step(r), cnt=sp_range_count(r);
  if(r.noend&&s>0&&n>cnt)sp_raise_cls("RangeError","integer overflow in Range#first");
  if(cnt>n)cnt=n;
  if(cnt<=0)return sp_IntArray_new();
  sp_IntArray *a=sp_IntArray_new_cap(cnt);
  uintptr_t v=(uintptr_t)r.first, step=(uintptr_t)s;
  for(sp_int i=0;i<cnt;i++){a->data[i]=(sp_int)v;v+=step;}
  a->len=cnt;
  return a;
}
/* The first n elements of the range, or all of them when it has fewer:
   what zip reads of a Range argument, which stops at its receiver's size
   (an endless one included, as CRuby's zip takes an infinite enumerator). */
static inline sp_IntArray *sp_range_to_ia_first(sp_Range r, sp_int n){
  if(r.nobeg)sp_raise_cls("TypeError","can't iterate from NilClass");
  sp_int s=sp_range_step(r);
  sp_int cnt=r.noend?n:sp_range_count(r);
  if(cnt>n)cnt=n;
  if(cnt<=0)return sp_IntArray_new();
  if(cnt>SP_ARY_MAX_SIZE)sp_ary_size_too_big();
  sp_IntArray *a=sp_IntArray_new_cap(cnt);
  uintptr_t v=(uintptr_t)r.first, step=(uintptr_t)s;
  for(sp_int i=0;i<cnt;i++){a->data[i]=(sp_int)v;v+=step;}
  a->len=cnt;
  return a;
}
/* A Float limit of upto / downto as an Integer bound, floor (upto) or ceil
   (downto): an infinite or out-of-range limit saturates (+Infinity is the
   endless bound) and NaN leaves nothing to enumerate. The plain cast was
   undefined behaviour there. */
static inline sp_int sp_flt_range_bound(sp_float f, int up){
  if(f!=f)return up?INTPTR_MIN+1:INTPTR_MAX-1;
  f=up?floor(f):ceil(f);
  if(f>=-(sp_float)INTPTR_MIN)return INTPTR_MAX;
  if(f<=(sp_float)INTPTR_MIN)return INTPTR_MIN+1;
  return (sp_int)f;
}
/* Last enumerated element (== first for an empty range), and the min/max of the
   enumerated set -- direction-aware, so a descending range reports them right. */
static inline sp_int sp_range_last_elem(sp_Range r){
  sp_int s=sp_range_step(r);
  if(sp_range_none(r,s))return r.first;
  uintptr_t by=sp_range_ustep(s), off=sp_range_span(r,s)/by*by;
  return (sp_int)(s>0?(uintptr_t)r.first+off:(uintptr_t)r.first-off);
}
/* min/max of an EMPTY (backwards, or exclusive single-point) range is nil --
   CRuby returns nil there. A descending step range (5.downto(1)) still
   enumerates, so only a positive-step empty span is nil (#2412). */
static inline void sp_range_min_check(sp_Range r){
  /* a beginless range has no minimum; an endless one's is its begin (#3668) */
  if(r.nobeg)sp_raise_cls("RangeError","cannot get the minimum of beginless range");
}
static inline sp_oint sp_range_min_v(sp_Range r){
  sp_range_min_check(r);
  if(r.noend)return sp_oint_of(r.first);
  if(sp_range_count(r)<=0)return sp_oint_nil(); sp_int a=r.first,b=sp_range_last_elem(r); return sp_oint_of(a<b?a:b); }
void sp_range_fend_max_raise(sp_Range r);
static inline sp_oint sp_range_max_v(sp_Range r){
  /* a beginless range's maximum is its end; an endless one has none (#3668) */
  /* a Float end (an infinite one too) is the maximum, which this Integer
     reader cannot answer */
  if(r.fe){if(r.nobeg == 0&&(sp_float)r.first>r.fend)return sp_oint_nil();sp_range_fend_max_raise(r);}
  if(r.noend)sp_raise_cls("RangeError","cannot get the maximum of endless range");
  if(r.nobeg)return sp_oint_of(r.excl?r.last-1:r.last);
  if(sp_range_count(r)<=0)return sp_oint_nil(); sp_int a=r.first,b=sp_range_last_elem(r); return sp_oint_of(a>b?a:b); }
/* Range#max / #min with a block on an open Range: CRuby's range_max and
   range_min refuse before iterating, by the end the walk would need and
   the comparison being the block's; materialized first, the walk's own
   TypeError ("can't iterate from NilClass") or RangeError ("cannot convert
   endless range to an array") spoke instead */
static inline void sp_range_minmax_blk_check(sp_Range r,int is_max){
  if(is_max){
    if(r.noend)sp_raise_cls("RangeError","cannot get the maximum of endless range");
    if(r.nobeg)sp_raise_cls("RangeError","cannot get the maximum of beginless range with custom comparison method");
  }else{
    if(r.nobeg)sp_raise_cls("RangeError","cannot get the minimum of beginless range");
    if(r.noend)sp_raise_cls("RangeError","cannot get the minimum of endless range with custom comparison method");
  }
}
/* == compares the ends as numbers ((1..2.0) == (1..2)), eql? by class too */
static inline sp_bool sp_range_eq(sp_Range a,sp_Range b){
  if(a.nobeg!=b.nobeg||a.noend!=b.noend)return FALSE;
  if(!a.fe&&!b.fe)return a.first==b.first&&a.last==b.last&&a.excl==b.excl;
  return a.first==b.first&&sp_range_end_num(a)==sp_range_end_num(b)&&sp_range_excl_end(a)==sp_range_excl_end(b);}
static inline sp_bool sp_range_eql(sp_Range a,sp_Range b){return (a.fe!=0)==(b.fe!=0)&&sp_range_eq(a,b);}
/* A beginless Integer-backed Range with a Float end (`values[i]..2.5` when
   values[i] is nil) represents the same Range as a beginless FloatRange
   (`..2.5`): both have begin nil and the same Float end and exclusivity. */
static inline sp_bool sp_range_frange_eql(sp_Range r, sp_FloatRange f) {
  if (!r.nobeg || !r.fe || !(f.omitted & SP_FRANGE_NO_BEGIN) ||
      (f.omitted & (SP_FRANGE_NO_END | SP_FRANGE_INT_END))) return FALSE;
  return sp_range_excl_end(r) == (f.excl != 0) && r.fend == f.last;
}

sp_bool sp_range_include(sp_Range *r, sp_int x);
sp_bool sp_range_cover_f(sp_Range *r, sp_float x);
const char *sp_range_str(sp_Range r);
const char *sp_range_str_raw(sp_Range r);
/* CRuby's rb_range_beg_len over a sequence of `len` (bytesplice's span): a
   beginless side from 0, an endless one to the end, a negative end from the
   end, the end clipped to `len`, a begin outside it a RangeError naming the
   Range, and a Float end no sp_int holds NUM2LONG's RangeError. */
static inline void sp_range_beg_len(sp_Range r0, sp_int len, sp_int *bp, sp_int *lp){
  if(r0.fe)sp_float_arg_check(r0.fend);
  sp_Range r=sp_range_ix(r0);
  sp_int b=r.nobeg?0:r.first,e=r.noend?len:r.last;
  if(b<0)b+=len;
  if(b<0||b>len)sp_raise_cls("RangeError",sp_sprintf("%s out of range",sp_range_str_raw(r0)));
  /* the end is clipped before an inclusive one steps past it, so an end
     at the top of sp_int cannot overflow */
  if(!r.noend){if(e<0)e+=len;if(!r.excl&&e<len)e++;}
  if(e>len)e=len;
  *bp=b;*lp=e<b?0:e-b;
}
const char *sp_range_inspect(sp_Range r);

/* Float/String Range value-type ops -- 0 optcarrot uses, bodies in
   lib/sp_cold.c (see sp_types.h for sp_FloatRange/sp_StrRange). */
sp_FloatRange sp_frange_new_box(sp_RbVal first, sp_RbVal last, sp_int excl);
/* A numeric endpoint for comparison, absent or in its original type. */
typedef struct { int nil, flt; sp_int i; sp_float f; } sp_range_end_t;
static inline sp_range_end_t sp_frange_lo(sp_FloatRange r) {
  return (sp_range_end_t){ !!(r.omitted & SP_FRANGE_NO_BEGIN), !(r.omitted & SP_FRANGE_INT_BEGIN), r.int_first, r.first };
}
static inline sp_range_end_t sp_frange_hi(sp_FloatRange r) {
  return (sp_range_end_t){ !!(r.omitted & SP_FRANGE_NO_END), !(r.omitted & SP_FRANGE_INT_END), r.int_last, r.last };
}
static inline sp_range_end_t sp_range_hi(sp_Range r) {
  return (sp_range_end_t){ !r.fe && r.noend, !!r.fe, r.last, r.fend };
}
/* Numeric order, or 2 for an unordered pair. */
static inline int sp_range_end_order(sp_range_end_t a, sp_range_end_t b) {
  if (!a.flt && !b.flt) return (a.i > b.i) - (a.i < b.i);
  if ((a.flt && a.f != a.f) || (b.flt && b.f != b.f)) return 2;
  if (a.flt && b.flt) return (a.f > b.f) - (a.f < b.f);
  return a.flt ? -sp_int_flt_cmp(b.i, a.f) : sp_int_flt_cmp(a.i, b.f);
}
static inline int sp_frange_order(sp_FloatRange r) {
  return sp_range_end_order(sp_frange_lo(r), sp_frange_hi(r));
}
sp_FloatRange sp_frange_new_o(sp_float f, sp_float l, sp_int e, sp_int om);
sp_bool sp_frange_cover(sp_FloatRange r, sp_float x);
sp_bool sp_frange_cover_i(sp_FloatRange r, sp_int x);
sp_bool sp_frange_eq(sp_FloatRange a, sp_FloatRange b);
static inline sp_bool sp_frange_eql(sp_FloatRange a, sp_FloatRange b) {
  return !((a.omitted ^ b.omitted) & (SP_FRANGE_INT_BEGIN | SP_FRANGE_INT_END)) && sp_frange_eq(a, b);
}
const char *sp_frange_inspect(sp_FloatRange r);
sp_RbVal sp_box_frange(sp_FloatRange v);
sp_float sp_frange_max(sp_FloatRange r);
static inline sp_StrRange sp_srange_new(struct sp_String_s *first, struct sp_String_s *last, sp_int exclusive) {
  return (sp_StrRange){ .first = first, .last = last, .excl = exclusive != 0 };
}
static inline struct sp_String_s *sp_srange_bound(sp_RbVal value) {
  if (value.tag == SP_TAG_NIL) return NULL;
  if (!sp_rbval_is_string(value)) sp_raise_cls("ArgumentError", "bad value for range");
  return value.v.p;
}
static inline sp_StrRange sp_srange_new_box(sp_RbVal first, sp_RbVal last, sp_int exclusive) {
  struct sp_String_s *begin = sp_srange_bound(first);
  struct sp_String_s *end = sp_srange_bound(last);
  return sp_srange_new(begin, end, exclusive);
}
static inline sp_StrRange sp_srange_value(const void *box) { return *(const sp_StrRange *)box; }
static inline const char *sp_srange_first(sp_StrRange r) { return r.first ? r.first->data : NULL; }
static inline const char *sp_srange_last(sp_StrRange r) { return r.last ? r.last->data : NULL; }
sp_StrArray *sp_srange_to_a(sp_StrRange r);
sp_StrArray *sp_srange_members(const char *first, const char *last, sp_int excl);
sp_StrArray *sp_srange_first_n(sp_RbVal box, sp_int n, int take);
sp_bool sp_srange_eq(sp_StrRange a, sp_StrRange b);
sp_bool sp_srange_cover(sp_StrRange r, const char *x);
sp_bool sp_srange_include(sp_StrRange r, const char *x);
const char *sp_srange_min_v(sp_StrRange r);
const char *sp_srange_max_v(sp_StrRange r);
const char *sp_srange_to_s(sp_StrRange r);
const char *sp_srange_inspect(sp_StrRange r);
sp_RbVal sp_box_srange(sp_StrRange v);

#endif
