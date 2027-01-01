/* sp_array.c -- cold typed-array operations (see sp_array.h).
 *
 * The hot accessors (new / push / pop / shift / get / set / length /
 * empty) are inline in sp_array.h and compiled per generated TU. The
 * out-of-line ops below -- sort / slice / dup / set algebra / join /
 * inspect-free reductions -- are cold (never on optcarrot's inner loop),
 * so they compile once into libspinel_rt.a instead of into every TU.
 *
 * They reach the GC string heap via sp_alloc.h and call back into the
 * inline core through sp_array.h; sp_sprintf / sp_raise_* are resolved
 * at the final link against the generated TU. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <float.h>
#include <stdint.h>
#include "sp_array.h"
#include "sp_random.h"  /* sp_krand_below for shuffle/sample */
#include "sp_string.h"   /* sp_String builder for join/to_poly */
#include "sp_inspect.h"  /* sp_inspect_container for the #inspect wrappers */
#include "sp_str.h"      /* sp_str_succ for from_string_range */

/* Issue #799: clamp e-s+1 against size_t overflow + an arbitrary sanity
   cap (1 << 30 elements; ~8 GB at 8 bytes/elem). Without the cap,
   `(1..INTPTR_MAX).to_a` overflows the realloc size_t to a tiny number,
   then writes past the allocation. */
sp_IntArray*sp_IntArray_from_range(sp_int s,sp_int e){sp_IntArray*a=sp_IntArray_new();/* the span in unsigned: e - s overflowed for bounds at the ends of sp_int */sp_int n=e<s?0:((uintptr_t)e-(uintptr_t)s>=(uintptr_t)(1LL<<30)?(sp_int)(1LL<<30):(sp_int)((uintptr_t)e-(uintptr_t)s)+1);if(n>(sp_int)(1LL<<30))n=(sp_int)(1LL<<30);if(n>a->cap)sp_IntArray_set_cap(a,n);for(sp_int i=0;i<n;i++)a->data[i]=s+i;a->len=n;return a;}
/* ---- nil-bitmap helpers for the cold ops ----
   An array that never held a nil keeps nilbits NULL and takes the plain
   paths below unchanged. One that did is handled in one of two ways: the
   bits of a copied span follow it (ia_bits_copy), or -- for the ops that
   permute or filter in place -- the window is read out as (value, nil)
   pairs, worked on, and written back with its bits (ia_pack / ia_unpack). */
static void ia_bits_copy(sp_IntArray*d,sp_int dpos,sp_IntArray*s,sp_int spos,sp_int n){if(!s||!s->nilbits||!sp_nilbits_any(s->nilbits,s->start+spos,s->start+spos+n))return;if(!d->nilbits)SP_NILBITS_NEW_A(d);for(sp_int i=0;i<n;i++)if(sp_nilbit_get(s->nilbits,s->start+spos+i))SP_NILBIT_SET_A(d, d->start+dpos+i);}
static sp_oint*ia_pack(sp_IntArray*a){sp_oint*p=(sp_oint*)sp_pl_alloc(sizeof(sp_oint)*(size_t)(a->len>0?a->len:1));if(!p)sp_oom_die();for(sp_int i=0;i<a->len;i++)p[i]=sp_IntArray_oget(a,i);return p;}
/* n <= the window's length: the pairs become the window, the rest of the old window is dropped */
static void ia_unpack(sp_IntArray*a,sp_oint*p,sp_int n){if(a->nilbits)sp_nilbits_clear_range(a->nilbits,a->start,a->start+a->len);for(sp_int i=0;i<n;i++){a->data[a->start+i]=p[i].v;if(p[i].nil){if(!a->nilbits)SP_NILBITS_NEW_A(a);SP_NILBIT_SET_A(a, a->start+i);}}a->len=n;sp_pl_free(p);}
static sp_ofloat*fa_pack(sp_FloatArray*a){sp_ofloat*p=(sp_ofloat*)sp_pl_alloc(sizeof(sp_ofloat)*(size_t)(a->len>0?a->len:1));if(!p)sp_oom_die();for(sp_int i=0;i<a->len;i++)p[i]=sp_FloatArray_oget(a,i);return p;}
static int ia_oeq(sp_oint x,sp_oint y){return x.nil?y.nil:(!y.nil&&x.v==y.v);}
static sp_bool ia_include_o(sp_IntArray*a,sp_oint o){return o.nil?sp_IntArray_has_nil(a):sp_IntArray_include(a,o.v);}
/* (beg..end).step(step) materialised as an IntArray. step==0 raises like
   CRuby; a negative step descends; exclusive ranges drop the endpoint. The
   loop tests the bound directly and guards v+=step, so a range near the
   sp_int limits (e.g. an endless range's INTPTR_MAX end) cannot overflow --
   signed integer overflow is undefined behaviour in C. */
sp_IntArray*sp_IntArray_from_range_step(sp_int beg,sp_int end,sp_int step,sp_int excl){
  if(step==0)sp_raise_cls("ArgumentError","step can't be 0");
  /* An endless range reaches here as INTPTR_MAX, so counting in unsigned
     arithmetic avoids overflow and refuses spans too large to materialize. */
  int forward = step > 0 ? (beg < end || (!excl && beg == end))
                         : (beg > end || (!excl && beg == end));
  if(!forward)return sp_IntArray_new();
  uintptr_t span = step > 0 ? (uintptr_t)end - (uintptr_t)beg
                            : (uintptr_t)beg - (uintptr_t)end;
  uintptr_t mag  = step > 0 ? (uintptr_t)step : (uintptr_t)0 - (uintptr_t)step;
  uintptr_t q    = excl ? (span - 1) / mag : span / mag;
  if(q >= (uintptr_t)(1LL<<30))
    sp_raise_cls("RangeError","range too large to materialize");
  sp_int cnt = (sp_int)(q + 1);
  sp_IntArray*a = sp_IntArray_new_cap(cnt);
  sp_int *d = a->data;
  uintptr_t u = (uintptr_t)beg, us = (uintptr_t)step;
  for(sp_int i=0;i<cnt;i++){
    d[i] = (sp_int)u;
    u += us;
  }
  a->len = cnt;
  return a;
}
sp_IntArray*sp_IntArray_dup(sp_IntArray*a){if(!a)return NULL;SP_GC_ROOT(a);sp_IntArray*b=a->len>0?sp_IntArray_new_cap(a->len):sp_IntArray_new();if(a->len>0){memcpy(b->data,a->data+a->start,sizeof(sp_int)*(size_t)a->len);b->len=a->len;ia_bits_copy(b,0,a,0,a->len);}return b;}
/* a[start, len] / a[start..end] for IntArray. Negative start counts from
   the end. start past the array length yields an empty result; len is
   clamped so we never read past the source. CRuby returns nil for
   out-of-bounds start; we return an empty IntArray since this typed
   collection has no nullable form. */
/* Slice length clamp, shared shape across every *_slice below and in
   sp_str.c / spinel_rt.h: written as `len > N - start`, never
   `start + len > N`. Ruby hands the length straight through from user code,
   so `a[1, 2**63-1]` reaches here with len == INT64_MAX; the sum then
   overflows, wraps negative, the guard reads FALSE, and the clamp is skipped
   entirely. The copy loop after it is bounded only by len, so it walks off the
   heap -- a segfault today on ordinary -O2 for an index CRuby answers fine.
   By this point start is already known to be in [0, N), so N - start cannot
   underflow. */
sp_IntArray*sp_IntArray_slice(sp_IntArray*a,sp_int start,sp_int len){SP_GC_ROOT(a);if(start<0)start+=a->len;if(start<0)start=0;if(start>=a->len||len<=0)return sp_IntArray_new();if(len>a->len-start)len=a->len-start;sp_IntArray*b=sp_IntArray_new_cap(len);memcpy(b->data,a->data+a->start+start,sizeof(sp_int)*(size_t)len);b->len=len;ia_bits_copy(b,0,a,start,len);return b;}
/* a[start..end] / a[start...end] with possibly negative endpoints.
   Normalize end against a->len first; the bare _slice already handles
   negative start. Issue #496. */
sp_IntArray*sp_IntArray_slice_range(sp_IntArray*a,sp_int start,sp_int end_,sp_int excl){SP_GC_ROOT(a);if(end_<0)end_+=a->len;if(start<0)start+=a->len;if(start<0||start>a->len)return NULL;/* a start outside [-len, len] is nil (#4524); start == len is [] */sp_int n=end_-start+(excl?0:1);if(n<0)n=0;return sp_IntArray_slice(a,start,n);}
/* `a.replace(a)` is a no-op in Ruby. Truncating first and copying after made
   it empty the array instead -- the source is the destination, so its length
   was already zero by the time the copy read it. The poly form takes the same
   guard.

   And a FROZEN receiver raises before the truncation, not after: every other
   mutator here checks, but replace did not, so `[1, 2].freeze.replace([3, 4])`
   quietly rewrote it. */
void sp_IntArray_replace(sp_IntArray*dst,sp_IntArray*src){if(dst->frozen){sp_raise_frozen_array_at(dst,SP_BUILTIN_INT_ARRAY);return;}if(dst==src)return;dst->len=0;dst->start=0;sp_IntArray_drop_nilbits(dst);if(src->len>dst->cap)sp_IntArray_set_cap(dst,src->len);memcpy(dst->data,src->data+src->start,sizeof(sp_int)*src->len);dst->len=src->len;ia_bits_copy(dst,0,src,0,src->len);}
/* The cold start-past-the-end splice: nil up to `s`, then the source. Kept
   apart so the splice's in-range path below is unchanged. */
#define SP_DEFINE_SPLICE_GAP(T, E, PUSH_NIL, PUSH_ELEM) \
  static SP_NOINLINE SP_COLD void T##_splice_gap(T *a, sp_int s, const E *src, sp_int srcn) { \
    SP_GC_ROOT(a); \
    E *sb = NULL; \
    if (srcn > 0) { \
      sb = (E *)sp_pl_alloc(sizeof(E) * (size_t)srcn); \
      if (!sb) sp_oom_die(); \
      memcpy(sb, src, sizeof(E) * (size_t)srcn); \
    } \
    while (a->len < s) PUSH_NIL(a); \
    for (sp_int i = 0; i < srcn; i++) PUSH_ELEM(a, sb[i]); \
    sp_pl_free(sb); \
  }

SP_DEFINE_SPLICE_GAP(sp_IntArray, sp_int, sp_IntArray_push_nil, sp_IntArray_push)
SP_DEFINE_SPLICE_GAP(sp_FloatArray, sp_float, sp_FloatArray_push_nil, sp_FloatArray_push)
/* arr[start,len] = src / arr[range] = src : remove `len` elements at `start`
   and insert the `srcn` elements of `src` in their place, shifting the tail.
   Reuses push so capacity growth + GC byte accounting stay in one place. src
   is snapshotted first so splicing an array into itself (`a[1,1]=a`) is safe.
   A start beyond the end pads the gap with nil (a set bit, or NULL in a
   String array) as CRuby does (the *_splice_gap helpers). */
static void sp_StrArray_ensure_cap(sp_StrArray *a, sp_int need) {
  if (need <= a->cap) return;
  if (a->head > 0) {
    SP_ARR_REBASE(a);
    if (need <= a->cap) return;
  }
  sp_int nc = a->cap * 2 + 1;
  if (nc < need) nc = need;
  if ((uintmax_t)nc > SIZE_MAX / sizeof(sp_strelem)) sp_oom_die();
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  if (a->data == a->inline_data) {
    sp_strelem *nd = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * (size_t)nc);
    if (!nd) sp_oom_die();
    if (a->len > 0) memcpy(nd, a->data, sizeof(sp_strelem) * (size_t)a->len);
    a->data = nd;
  } else {
    sp_gc_bytes_sub(sizeof(sp_strelem) * (size_t)a->cap);
    h->size -= sizeof(sp_strelem) * (size_t)a->cap;
    sp_strelem *nd = (sp_strelem *)sp_pl_realloc(a->data, sizeof(sp_strelem) * (size_t)nc);
    if (!nd) sp_oom_die();
    a->data = nd;
  }
  a->cap = nc;
  h->size += sizeof(sp_strelem) * (size_t)nc;
  sp_gc_bytes_add(sizeof(sp_strelem) * (size_t)nc);
}
SP_NOINLINE void sp_IntArray_splice_slow(sp_IntArray*a,sp_int start,sp_int len,const sp_int*src,sp_int srcn){
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}
  /* The equal-length overwrite and in-place memmove paths below never collect
     (only sp_pl_alloc / sp_pl_realloc), so they need no GC root. */
  sp_int alen=a->len,s=start;
  if(s<0)s+=alen;
  if(len<0){sp_raise_cls("IndexError",sp_sprintf("negative length (%lld)",(long long)len));return;}
  if(s<0){sp_raise_cls("IndexError",sp_sprintf("index %lld too small for array; minimum: %lld",(long long)start,(long long)-alen));return;}
  if(s>alen){sp_IntArray_splice_gap(a,s,src,srcn);return;}
  if(len>alen-s)len=alen-s;
  /* Equal-length replacement is a pure overwrite: no length change, no
     capacity growth, no tail shift. memmove, since src may alias a's own
     buffer (self-splice). This is the hot shape (optcarrot's per-tile
     `@bg_pixels[x, 8] = <8-elem row>`). */
  if(len==srcn){if(SP_UNLIKELY(a->nilbits))sp_nilbits_clear_range(a->nilbits,a->start+s,a->start+s+srcn);if(srcn>0)memmove(a->data+a->start+s,src,sizeof(sp_int)*(size_t)srcn);return;}
  if(srcn>SP_ARY_MAX_SIZE-(alen-len))sp_ary_size_too_big();
  sp_int newlen=alen-len+srcn;
  sp_int tail_from=s+len,tail_n=alen-tail_from;
  sp_int*sb=NULL;
  if(srcn>0&&src){
    uintptr_t sbeg=(uintptr_t)src,abeg=(uintptr_t)a->data,aend=(uintptr_t)(a->data+a->cap);
    size_t sbytes=sizeof(sp_int)*(size_t)srcn;
    if(sbeg<aend&&(sbeg>=abeg||abeg-sbeg<sbytes)){
      sb=(sp_int*)sp_pl_alloc(sbytes);if(!sb)sp_oom_die();
      memcpy(sb,src,sbytes);
      src=sb;
    }
  }
  if(a->start+newlen>a->cap){
    if(a->start>0){
      if(alen>0){
        memmove(a->data,a->data+a->start,sizeof(sp_int)*(size_t)alen);
        if(SP_UNLIKELY(a->nilbits))SP_NILBITS_MOVE_A(a,a->cap,a->start,0,alen);
      }
      a->start=0;
    }
    if(newlen>a->cap){
      sp_int nc=a->cap*2+1;
      if(nc<newlen)nc=newlen;
      sp_IntArray_set_cap(a,nc);
    }
  }
  sp_int*d=a->data+a->start;
  if(tail_n>0)memmove(d+s+srcn,d+tail_from,sizeof(sp_int)*(size_t)tail_n);
  if(srcn>0)memcpy(d+s,src,sizeof(sp_int)*(size_t)srcn);
  if(SP_UNLIKELY(a->nilbits)){
    if(tail_n>0)SP_NILBITS_MOVE_A(a,a->cap,a->start+tail_from,a->start+s+srcn,tail_n);
    sp_nilbits_clear_range(a->nilbits,a->start+s,a->start+s+srcn);
    if(newlen<alen)sp_nilbits_clear_range(a->nilbits,a->start+newlen,a->start+alen);
  }
  a->len=newlen;
  if(sb)sp_pl_free(sb);
}
/* `a.concat(src)` of the same Integer kind: the room is made once and the
   elements are copied in one move, each nil with its bit. A loop of
   sp_IntArray_push_o in the generated code costs what gcc's inliner
   decides, and a large unit at its budget left the push out of line:
   optcarrot's APU#flush_sound took 1.5% more instructions for it. */
void sp_IntArray_append_o(sp_IntArray*a,sp_IntArray*src){
  if (SP_UNLIKELY(!a)) sp_nil_recv("concat"); if (!src)return;
  if(a->frozen){sp_raise_frozen_array_at(a,SP_BUILTIN_INT_ARRAY);return;}
  sp_int n=src->len;if(n<=0)return;
  if(a->start+a->len+n>a->cap){
    if(a->start>0){memmove(a->data,a->data+a->start,sizeof(sp_int)*a->len);if(SP_UNLIKELY(a->nilbits))SP_NILBITS_MOVE_A(a,a->cap,a->start,0,a->len);a->start=0;}
    if(a->len+n>a->cap)sp_IntArray_set_cap(a,(a->len+n)*2+1);
  }
  /* (src may be a: its first n elements sit below the room written here) */
  memcpy(a->data+a->start+a->len,src->data+src->start,sizeof(sp_int)*(size_t)n);
  if(SP_UNLIKELY(src->nilbits)){
    for(sp_int i=0;i<n;i++)if(sp_nilbit_get(src->nilbits,src->start+i)){if(!a->nilbits)SP_NILBITS_NEW_A(a);SP_NILBIT_SET_A(a,a->start+a->len+i);}
  }
  a->len+=n;
}
/* the splice of a whole typed array, whose nil elements come along */
void sp_IntArray_splice_o(sp_IntArray*a,sp_int start,sp_int len,sp_IntArray*src){
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  /* a source with no bits is the plain splice, which roots what it needs */
  if(!src||!src->nilbits){sp_IntArray_splice(a,start,len,src?src->data+src->start:NULL,src?src->len:0);return;}
  SP_GC_ROOT(a);SP_GC_ROOT(src);
  sp_oint*p=ia_pack(src);sp_int n=src->len;
  sp_int*vals=(sp_int*)sp_pl_alloc(sizeof(sp_int)*(size_t)(n>0?n:1));if(!vals)sp_oom_die();
  for(sp_int i=0;i<n;i++)vals[i]=p[i].v;
  sp_int alen=a->len,s=start;if(s<0)s+=alen;
  sp_IntArray_splice(a,start,len,vals,n);
  if(!a->frozen&&s>=0){if(!a->nilbits)SP_NILBITS_NEW_A(a);for(sp_int i=0;i<n;i++)if(p[i].nil)SP_NILBIT_SET_A(a, a->start+s+i);}
  sp_pl_free(vals);sp_pl_free(p);
}
void sp_FloatArray_splice(sp_FloatArray*a,sp_int start,sp_int len,const sp_float*src,sp_int srcn){
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return;}
  sp_int alen=a->len,s=start;
  if(s<0)s+=alen;
  if(len<0){sp_raise_cls("IndexError",sp_sprintf("negative length (%lld)",(long long)len));return;}
  if(s<0){sp_raise_cls("IndexError",sp_sprintf("index %lld too small for array; minimum: %lld",(long long)start,(long long)-alen));return;}
  if(s>alen){sp_FloatArray_splice_gap(a,s,src,srcn);return;}
  if(len>alen-s)len=alen-s;
  if(len==srcn){if(SP_UNLIKELY(a->nilbits))sp_nilbits_clear_range(a->nilbits,s,s+srcn);if(srcn>0)memmove(a->data+s,src,sizeof(sp_float)*(size_t)srcn);return;}  /* see the int form */
  if(srcn>SP_ARY_MAX_SIZE-(alen-len))sp_ary_size_too_big();
  sp_int newlen=alen-len+srcn;
  sp_int tail_from=s+len,tail_n=alen-tail_from;
  sp_float*sb=NULL;
  if(srcn>0&&src){
    uintptr_t sbeg=(uintptr_t)src,abeg=(uintptr_t)SP_ARR_BUF(a),aend=(uintptr_t)(a->data+a->cap);
    size_t sbytes=sizeof(sp_float)*(size_t)srcn;
    if(sbeg<aend&&(sbeg>=abeg||abeg-sbeg<sbytes)){
      sb=(sp_float*)sp_pl_alloc(sbytes);if(!sb)sp_oom_die();
      memcpy(sb,src,sbytes);
      src=sb;
    }
  }
  if(newlen>a->cap){
    sp_int nc=a->cap*2+1;
    if(nc<newlen)nc=newlen;
    sp_FloatArray_set_cap(a,nc);
  }
  if(tail_n>0)memmove(a->data+s+srcn,a->data+tail_from,sizeof(sp_float)*(size_t)tail_n);
  if(srcn>0)memcpy(a->data+s,src,sizeof(sp_float)*(size_t)srcn);
  if(SP_UNLIKELY(a->nilbits)){
    if(tail_n>0)SP_NILBITS_MOVE_A(a,a->cap,tail_from,s+srcn,tail_n);
    sp_nilbits_clear_range(a->nilbits,s,s+srcn);
    if(newlen<alen)sp_nilbits_clear_range(a->nilbits,newlen,alen);
  }
  a->len=newlen;
  if(sb)sp_pl_free(sb);
}
void sp_FloatArray_splice_o(sp_FloatArray*a,sp_int start,sp_int len,sp_FloatArray*src){
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  /* a source with no bits is the plain splice, which roots what it needs */
  if(!src||!src->nilbits){sp_FloatArray_splice(a,start,len,src?src->data:NULL,src?src->len:0);return;}
  SP_GC_ROOT(a);SP_GC_ROOT(src);
  sp_ofloat*p=fa_pack(src);sp_int n=src->len;
  sp_float*vals=(sp_float*)sp_pl_alloc(sizeof(sp_float)*(size_t)(n>0?n:1));if(!vals)sp_oom_die();
  for(sp_int i=0;i<n;i++)vals[i]=p[i].v;
  sp_int alen=a->len,s=start;if(s<0)s+=alen;
  sp_FloatArray_splice(a,start,len,vals,n);
  if(!a->frozen&&s>=0){if(!a->nilbits)SP_NILBITS_NEW_A(a);for(sp_int i=0;i<n;i++)if(p[i].nil)SP_NILBIT_SET_A(a, s+i);}
  sp_pl_free(vals);sp_pl_free(p);
}
/* A String array's nil is NULL, as a past-the-end `a[i] = s` pads it. The
   source strings stay reachable through the caller's array: a is not
   truncated here, so the raw snapshot needs no rooted holder. */
#define SP_STRARR_PUSH_NIL(a) sp_StrArray_push_e((a), NULL)
SP_DEFINE_SPLICE_GAP(sp_StrArray, sp_strelem, SP_STRARR_PUSH_NIL, sp_StrArray_push_e)
#undef SP_STRARR_PUSH_NIL
#undef SP_DEFINE_SPLICE_GAP
void sp_StrArray_splice(sp_StrArray*a,sp_int start,sp_int len,const sp_strelem*src,sp_int srcn){
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}
  sp_int alen=a->len,s=start;
  if(s<0)s+=alen;
  if(len<0){sp_raise_cls("IndexError",sp_sprintf("negative length (%lld)",(long long)len));return;}
  if(s<0){sp_raise_cls("IndexError",sp_sprintf("index %lld too small for array; minimum: %lld",(long long)start,(long long)-alen));return;}
  if(s>alen){sp_StrArray_splice_gap(a,s,src,srcn);return;}
  if(len>alen-s)len=alen-s;
  if(len==srcn){if(srcn>0){sp_gc_wb((void*)a);memmove(a->data+s,src,sizeof(sp_strelem)*(size_t)srcn);}return;}
  if(srcn>SP_ARY_MAX_SIZE-(alen-len))sp_ary_size_too_big();
  sp_int newlen=alen-len+srcn;
  sp_int tail_from=s+len,tail_n=alen-tail_from;
  sp_strelem*sb=NULL;
  if(srcn>0&&src){
    uintptr_t sbeg=(uintptr_t)src,abeg=(uintptr_t)SP_ARR_BUF(a),aend=(uintptr_t)(a->data+a->cap);
    size_t sbytes=sizeof(sp_strelem)*(size_t)srcn;
    if(sbeg<aend&&(sbeg>=abeg||abeg-sbeg<sbytes)){
      sb=(sp_strelem*)sp_pl_alloc(sbytes);if(!sb)sp_oom_die();
      memcpy(sb,src,sbytes);
      src=sb;
    }
  }
  /* sp_StrArray_ensure_cap uses only sp_pl_alloc / sp_pl_realloc and never
     collects, so the tail elements stay live in place across the resize. */
  sp_StrArray_ensure_cap(a,newlen);
  if(tail_n>0)memmove(a->data+s+srcn,a->data+tail_from,sizeof(sp_strelem)*(size_t)tail_n);
  if(srcn>0){sp_gc_wb((void*)a);memcpy(a->data+s,src,sizeof(sp_strelem)*(size_t)srcn);}
  a->len=newlen;
  if(sb)sp_pl_free(sb);
}
/* poly-array splice: like the typed forms but elements are boxed, so a nil gap
   (start past the end) is filled with nil rather than raising. Ruby's `a[s,l]=`
   splices the RHS's elements when it is an Array, else inserts it as one
   element -- a runtime fact decided here from src's class id. */
/* Ensure a->cap >= need, rebasing any front headroom first. Uses only
   sp_pl_alloc / sp_pl_realloc and never collects. */
static void sp_PolyArray_ensure_cap(sp_PolyArray *a, sp_int need) {
  if (need <= a->cap) return;
  if (a->head > 0) {
    SP_ARR_REBASE(a);
    if (need <= a->cap) return;
  }
  sp_int nc = a->cap * 2 + 1;
  if (nc < need) nc = need;
  sp_PolyArray_grow_to(a, nc);
}
static inline void sp_PolyArray_write_src(sp_RbVal *dst, int src_kind, sp_RbVal src, sp_int srcn, int use_memmove) {
  switch (src_kind) {
    case SP_BUILTIN_POLY_ARRAY:
      if (use_memmove) memmove(dst, ((sp_PolyArray *)src.v.p)->data, sizeof(sp_RbVal) * (size_t)srcn);
      else memcpy(dst, ((sp_PolyArray *)src.v.p)->data, sizeof(sp_RbVal) * (size_t)srcn);
      break;
    case SP_BUILTIN_INT_ARRAY:  { sp_IntArray *x = (sp_IntArray *)src.v.p; for (sp_int i = 0; i < srcn; i++) dst[i] = sp_IntArray_box_elem(x, i); break; }
    case SP_BUILTIN_SYM_ARRAY:  { sp_IntArray *x = (sp_IntArray *)src.v.p; for (sp_int i = 0; i < srcn; i++) dst[i] = sp_IntArray_elem_nil(x, i) ? sp_box_nil() : sp_box_sym((sp_sym)x->data[x->start + i]); break; }
    case SP_BUILTIN_FLT_ARRAY:  { sp_FloatArray *x = (sp_FloatArray *)src.v.p; for (sp_int i = 0; i < srcn; i++) dst[i] = sp_FloatArray_box_elem(x, i); break; }
    case SP_BUILTIN_STR_ARRAY:  { sp_StrArray *x = (sp_StrArray *)src.v.p; for (sp_int i = 0; i < srcn; i++) dst[i] = SP_SEBOX(x->data[i]); break; }
    case SP_BUILTIN_PTR_ARRAY:  { sp_PtrArray *x = (sp_PtrArray *)src.v.p; for (sp_int i = 0; i < srcn; i++) dst[i] = sp_PtrArray_elem_box(x, x->data[i]); break; }
    default: dst[0] = src; break;
  }
}
void sp_PolyArray_splice(sp_PolyArray*a,sp_int start,sp_int len,sp_RbVal src){ src = sp_arr_res(src);
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);return;}
  sp_int alen=a->len,s=start;
  if(s<0)s+=alen;
  if(len<0){sp_raise_cls("IndexError",sp_sprintf("negative length (%lld)",(long long)len));return;}
  if(s<0){sp_raise_cls("IndexError",sp_sprintf("index %lld too small for array; minimum: %lld",(long long)start,(long long)-alen));return;}
  /* src's class id decides array-vs-single-element (Ruby splices an Array RHS,
     inserts anything else). None of the boxing or capacity calls below collect,
     so the tail stays live in place across the single resize + memmove. */
  sp_int srcn=1;
  int src_kind=0;
  if(src.tag==SP_TAG_OBJ&&src.v.p){
    switch(src.cls_id){
      case SP_BUILTIN_POLY_ARRAY: src_kind=SP_BUILTIN_POLY_ARRAY; srcn=((sp_PolyArray*)src.v.p)->len; break;
      case SP_BUILTIN_INT_ARRAY: {
        const sp_IntArray *x = (const sp_IntArray *)src.v.p;
        src_kind=SP_BUILTIN_INT_ARRAY;
        srcn=x->len;
        if(len==srcn && len>0 && s<=alen-len && !x->nilbits){
          /* An in-place overwrite with immediate Integers adds no GC edges. */
          const sp_int *restrict data = x->data + x->start;
          sp_RbVal *restrict dst = a->data + s;
          for(sp_int i=0;i<len;i++) dst[i]=sp_box_int(data[i]);
          return;
        }
        break;
      }
      case SP_BUILTIN_SYM_ARRAY:  src_kind=SP_BUILTIN_SYM_ARRAY;  srcn=((sp_IntArray*)src.v.p)->len;  break;
      case SP_BUILTIN_FLT_ARRAY:  src_kind=SP_BUILTIN_FLT_ARRAY;  srcn=((sp_FloatArray*)src.v.p)->len; break;
      case SP_BUILTIN_STR_ARRAY:  src_kind=SP_BUILTIN_STR_ARRAY;  srcn=((sp_StrArray*)src.v.p)->len;  break;
      case SP_BUILTIN_PTR_ARRAY:  src_kind=SP_BUILTIN_PTR_ARRAY;  srcn=((sp_PtrArray*)src.v.p)->len;  break;
      default: break;
    }
  }
  sp_int gap=0,tail_from,tail_n;
  if(s<=alen){if(len>alen-s)len=alen-s;tail_from=s+len;tail_n=alen-tail_from;}
  else{gap=s-alen;len=0;tail_from=alen;tail_n=0;}
  /* Equal-length replacement inside the array is a pure overwrite (#4841). */
  if(gap==0&&len==srcn){
    if(srcn>0){sp_gc_wb((void*)a);sp_PolyArray_write_src(a->data+s,src_kind,src,srcn,1);}
    return;
  }
  if(s>SP_ARY_MAX_SIZE||srcn>SP_ARY_MAX_SIZE-s||tail_n>SP_ARY_MAX_SIZE-(s+srcn))sp_ary_size_too_big();
  sp_int newlen=s+srcn+tail_n;
  sp_RbVal*sb=NULL;
  if(src_kind==SP_BUILTIN_POLY_ARRAY&&src.v.p==(void*)a&&srcn>0){
    sb=(sp_RbVal*)sp_pl_alloc(sizeof(sp_RbVal)*(size_t)srcn);
    if(!sb)sp_oom_die();
    memcpy(sb,a->data,sizeof(sp_RbVal)*(size_t)srcn);
  }
  sp_PolyArray_ensure_cap(a,newlen);
  sp_gc_wb((void*)a);
  if(tail_n>0)memmove(a->data+s+srcn,a->data+tail_from,sizeof(sp_RbVal)*(size_t)tail_n);
  for(sp_int i=0;i<gap;i++)a->data[alen+i]=sp_box_nil();
  if(srcn>0){
    if(sb)memcpy(a->data+s,sb,sizeof(sp_RbVal)*(size_t)srcn);
    else sp_PolyArray_write_src(a->data+s,src_kind,src,srcn,0);
  }
  a->len=newlen;
  if(sb)sp_pl_free(sb);
}
void sp_IntArray_reverse_bang(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("reverse!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}if(SP_UNLIKELY(a->nilbits)){sp_oint*p=ia_pack(a);for(sp_int i=0,j=a->len-1;i<j;i++,j--){sp_oint t=p[i];p[i]=p[j];p[j]=t;}ia_unpack(a,p,a->len);return;}for(sp_int i=0,j=a->len-1;i<j;i++,j--){sp_int t=a->data[a->start+i];a->data[a->start+i]=a->data[a->start+j];a->data[a->start+j]=t;}}
/* Array#rotate!: move the first n elements to the end. Two block moves --
   save the smaller side, slide the rest, write the saved side back -- rather
   than the triple-reverse's ~1.5n element swaps. The saved side is at most
   half the array, so a small stack buffer covers the sizes that matter (a
   16-element PPU pixel row is rotated once per tile fetch). */
SP_NOINLINE void sp_IntArray_rotate_bang_slow(sp_IntArray*a,sp_int n){SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("rotate!");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}
  if(a->len<=0)return;
  /* already in range is the usual count (a window rotated by part of its
     length): two divisions per call otherwise, on every tile */
  if(n<0||n>=a->len)n=((n%a->len)+a->len)%a->len;
  if(n==0)return;
  if(SP_UNLIKELY(a->nilbits)){sp_oint*p=ia_pack(a);sp_oint*q=(sp_oint*)sp_pl_alloc(sizeof(sp_oint)*(size_t)a->len);if(!q)sp_oom_die();for(sp_int i=0;i<a->len;i++)q[i]=p[(i+n)%a->len];sp_pl_free(p);ia_unpack(a,q,a->len);return;}
  /* Rotating left by n is "the first n elements move to the end", and the
     window already carries its own start offset (the same one push_grow slides
     home). So it is one copy of n words and an index bump, where the in-place
     form below costs a copy of n, a move of len-n, and a copy back -- three
     times the traffic for optcarrot's 16-word pixel window rotated by eight,
     twice per tile. Headroom past the window is what pays for it: grow once to
     hold a few rotations, and slide home when it runs out, which amortizes to
     well under the old cost. */
  if(a->start+a->len+n>a->cap && a->len+n<=a->cap && a->start>0){
    memmove(a->data,a->data+a->start,sizeof(sp_int)*(size_t)a->len);
    a->start=0;
  }
  /* Only grow for a window small enough that the headroom is cheap and the
     rotation is plausibly repeated (a pixel window, a ring of recent values).
     A one-shot rotate of a large array would pay a doubled buffer for a copy
     it never repeats, so that keeps the in-place form. */
  if(a->start+a->len+n>a->cap && a->len+n>a->cap && a->len<=256){
    sp_int nc=a->len*2+n;
    sp_int*nd=(sp_int*)sp_pl_alloc(sizeof(sp_int)*(size_t)nc);
    if(nd){
      memcpy(nd,a->data+a->start,sizeof(sp_int)*(size_t)a->len);
      sp_pl_free(a->data); a->data=nd; a->start=0;
      sp_gc_payload_resize(a,sizeof(sp_int)*(size_t)a->cap,sizeof(sp_int)*(size_t)nc);   /* as sp_IntArray_set_cap counts it */
      a->cap=nc;
    }
  }
  if(a->start+a->len+n<=a->cap){
    memcpy(a->data+a->start+a->len,a->data+a->start,sizeof(sp_int)*(size_t)n);
    a->start+=n;
    return;
  }
  sp_int*d=a->data+a->start;
  sp_int rest=a->len-n;
  sp_int keep=n<rest?n:rest;          /* the side we buffer */
  sp_int stackbuf[32];
  sp_int*t=keep<=32?stackbuf:(sp_int*)sp_pl_alloc(sizeof(sp_int)*(size_t)keep);
  if(!t)sp_oom_die();
  if(n<=rest){                          /* buffer the head, slide the tail down */
    memcpy(t,d,sizeof(sp_int)*(size_t)n);
    memmove(d,d+n,sizeof(sp_int)*(size_t)rest);
    memcpy(d+rest,t,sizeof(sp_int)*(size_t)n);
  }
  else{                                 /* buffer the tail, slide the head up */
    memcpy(t,d+n,sizeof(sp_int)*(size_t)rest);
    memmove(d+rest,d,sizeof(sp_int)*(size_t)n);
    memcpy(d,t,sizeof(sp_int)*(size_t)rest);
  }
  if(t!=stackbuf)sp_pl_free(t);
}
/* Sorting an Integer or a Float Array by value: an introsort whose
   comparison is the element type's `<` written in place, where qsort
   called a comparison function per comparison. A run already in order
   returns at once and a strictly descending one is reversed; partitions
   pick the median of three (of three medians past 128 elements), a short
   range ends in insertion sort, and a recursion past twice the log of the
   length goes to heapsort. Equal Integers are the same value, so the
   order among them is not observable; a Float Array takes this path only
   when equal elements are the same value too (no NaN, not both 0.0 and
   -0.0: sp_fsort_fits), qsort's order otherwise. */
static inline size_t sp_strelem_len(sp_strelem e) {
  if (SP_UNLIKELY(!e)) return 0;
  int64_t l = e->len;
  return SP_LIKELY(l != (int64_t)SP_STR_LEN_UNSET) ? (size_t)l : strlen(e->data);
}
static inline int sp_str_elem_lt(sp_strelem ea, sp_strelem eb) {
  if (ea == eb) return 0;
  size_t la = sp_strelem_len(ea), lb = sp_strelem_len(eb);
  size_t n = la < lb ? la : lb;
  if (n > 0) {
    const char *da = ea->data, *db = eb->data;
    unsigned char ca = (unsigned char)da[0], cb = (unsigned char)db[0];
    if (ca != cb) return ca < cb;
    if (n > 1) {
      int r = memcmp(da + 1, db + 1, n - 1);
      if (r != 0) return r < 0;
    }
  }
  if (la != lb) return la < lb;
  if (la == 0) return 0;
  int ba = sp_str_is_binary(ea->data), bb = sp_str_is_binary(eb->data);
  if (ba == bb) return 0;
  if (sp_str_is_ascii7(ea->data) || sp_bytes_all_ascii(ea->data, la)) return 0;
  return ba ? 1 : 0;
}
#define SP_SORT_SMALL 24
static int sp_sort_depth(sp_int n) { int d = 0; while (n > 1) { n >>= 1; d++; } return 2 * d + 2; }
#define SP_LT_NUM(a, b) ((a) < (b))
#define SP_DEFINE_INTROSORT(PFX, T, LT) \
  static void PFX##_ins(T *v, sp_int n) { \
    for (sp_int i = 1; i < n; i++) { \
      T x = v[i]; sp_int j = i; \
      while (j > 0 && LT(x, v[j - 1])) { v[j] = v[j - 1]; j--; } \
      v[j] = x; \
    } \
  } \
  static void PFX##_sift(T *v, sp_int n, sp_int i) { \
    T x = v[i]; \
    for (;;) { \
      sp_int c = 2 * i + 1; \
      if (c >= n) break; \
      if (c + 1 < n && LT(v[c], v[c + 1])) c++; \
      if (!LT(x, v[c])) break; \
      v[i] = v[c]; i = c; \
    } \
    v[i] = x; \
  } \
  static void PFX##_heap(T *v, sp_int n) { \
    for (sp_int i = n / 2 - 1; i >= 0; i--) PFX##_sift(v, n, i); \
    for (sp_int e = n - 1; e > 0; e--) { T t = v[0]; v[0] = v[e]; v[e] = t; PFX##_sift(v, e, 0); } \
  } \
  static sp_int PFX##_med3(T *v, sp_int a, sp_int b, sp_int c) { \
    return LT(v[a], v[b]) ? (LT(v[b], v[c]) ? b : (LT(v[a], v[c]) ? c : a)) \
                          : (LT(v[a], v[c]) ? a : (LT(v[b], v[c]) ? c : b)); \
  } \
  static void PFX##_rec(T *v, sp_int n, int depth) { \
    while (n > SP_SORT_SMALL) { \
      if (depth-- <= 0) { PFX##_heap(v, n); return; } \
      sp_int m = n / 2, pi; \
      if (n > 128) { \
        sp_int e = n / 8; \
        pi = PFX##_med3(v, PFX##_med3(v, 0, e, 2 * e), PFX##_med3(v, m - e, m, m + e), \
                        PFX##_med3(v, n - 1 - 2 * e, n - 1 - e, n - 1)); \
      } else { \
        pi = PFX##_med3(v, 0, m, n - 1); \
      } \
      /* (the pivot first: the Hoare split then leaves both sides non-empty) */ \
      { T t = v[0]; v[0] = v[pi]; v[pi] = t; } \
      T p = v[0]; sp_int i = -1, j = n; \
      for (;;) { \
        do i++; while (LT(v[i], p)); \
        do j--; while (LT(p, v[j])); \
        if (i >= j) break; \
        T t = v[i]; v[i] = v[j]; v[j] = t; \
      } \
      sp_int ln = j + 1; \
      if (ln < n - ln) { PFX##_rec(v, ln, depth); v += ln; n -= ln; } \
      else { PFX##_rec(v + ln, n - ln, depth); n = ln; } \
    } \
    PFX##_ins(v, n); \
  } \
  static void PFX##_core(T *v, sp_int n) { \
    sp_int k = 1; while (k < n && !LT(v[k], v[k - 1])) k++; \
    if (k == n) return; \
    if (k == 1) { \
      while (k < n && LT(v[k], v[k - 1])) k++; \
      if (k == n) { for (sp_int i = 0, j = n - 1; i < j; i++, j--) { T t = v[i]; v[i] = v[j]; v[j] = t; } return; } \
    } \
    PFX##_rec(v, n, sp_sort_depth(n)); \
  }

SP_DEFINE_INTROSORT(sp_isort, sp_int, SP_LT_NUM)
SP_DEFINE_INTROSORT(sp_fsort, sp_float, SP_LT_NUM)
SP_DEFINE_INTROSORT(sp_ssort, sp_strelem, sp_str_elem_lt)
#undef SP_DEFINE_INTROSORT
#undef SP_LT_NUM

static void sp_isort(sp_int *v, sp_int n) {
  if (n < 2) return;
  sp_isort_core(v, n);
}
/* no NaN, and not both signs of zero: equal elements are the same value */
static int sp_fsort_fits(const sp_float *v, sp_int n) {
  int pz = 0, nz = 0;
  for (sp_int i = 0; i < n; i++) {
    sp_float x = v[i];
    if (x != x) return 0;
    if (x == 0) { if (signbit(x)) nz = 1; else pz = 1; }
  }
  return !(pz && nz);
}
static int _sp_float_cmp(const void *a, const void *b);
static void sp_fsort(sp_float *v, sp_int n) {
  if (n < 2) return;
  if (!sp_fsort_fits(v, n)) { qsort(v, (size_t)n, sizeof(sp_float), _sp_float_cmp); return; }
  sp_fsort_core(v, n);
}
/* sort with a nil element: nil against a number is CRuby's ArgumentError
   (sp_IntArray_nil_cmp_ck), and an array of nils alone is already sorted */
static int ia_sort_nils(sp_IntArray*a){if(!a->nilbits)return 0;sp_IntArray_nil_cmp_ck(a);return sp_IntArray_has_nil(a);}
sp_IntArray*sp_IntArray_sort(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sort");sp_IntArray*b=sp_IntArray_dup(a);if(ia_sort_nils(b))return b;sp_isort(b->data+b->start,b->len);return b;}
void sp_IntArray_sort_bang(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sort!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}if(ia_sort_nils(a))return;sp_isort(a->data+a->start,a->len);}
/* The Array set operations (uniq, uniq!, &, |, -, intersect?) asked
   include? of a growing or a foreign array once per element: quadratic, so
   `uniq` of 100,000 Integers made billions of compares where CRuby, which
   hashes past 16 elements, makes 100,000 probes. Past SP_SETOP_LINEAR
   elements they now probe an open-addressed set; below it the scan, cheaper
   than building one, stays. The answers do not change: the first occurrence
   is kept, in the receiver's order, by the same equality as before. The table
   is malloc'd and holds nothing the collector must see -- Integers are
   values, and a String in it is also in an array the operation roots. */
#define SP_SETOP_LINEAR 16
typedef struct { sp_int *k; unsigned char *used; size_t mask; int has_nil; } sp_iset;
static void sp_iset_init(sp_iset *t, sp_int n) {
  if (n < 0 || (size_t)n > SIZE_MAX / (2 * sizeof(sp_int))) sp_oom_die();
  size_t cap = 32;
  while (cap < (size_t)n * 2) {
    if (cap > SIZE_MAX / (2 * sizeof(sp_int))) sp_oom_die();
    cap <<= 1;
  }
  t->k = (sp_int *)malloc(cap * sizeof(sp_int));
  t->used = (unsigned char *)calloc(cap, 1);
  if (!t->k || !t->used) sp_oom_die();
  t->mask = cap - 1;
  t->has_nil = 0;
}
static size_t sp_iset_slot(const sp_iset *t, sp_int v) {
  uint64_t h = (uint64_t)v;
  h ^= h >> 33;
  h *= 0xff51afd7ed558ccdULL;
  h ^= h >> 33;
  size_t i = (size_t)h & t->mask;
  while (t->used[i] && t->k[i] != v) i = (i + 1) & t->mask;
  return i;
}
/* 1 when v was not in the set yet (it is now) */
static int sp_iset_add(sp_iset *t, sp_int v) {
  size_t i = sp_iset_slot(t, v);
  if (t->used[i]) return 0;
  t->used[i] = 1;
  t->k[i] = v;
  return 1;
}
static int sp_iset_add_o(sp_iset *t, sp_oint o) {
  if (o.nil) { if (t->has_nil) return 0; t->has_nil = 1; return 1; }
  return sp_iset_add(t, o.v);
}
static int sp_iset_has(const sp_iset *t, sp_int v) { return t->used[sp_iset_slot(t, v)] != 0; }
static int sp_iset_has_o(const sp_iset *t, sp_oint o) { return o.nil ? (t->has_nil != 0) : sp_iset_has(t, o.v); }
/* 3-state take for single-table intersect: 1 -> 2 on first hit, else 0 */
static int sp_iset_take(sp_iset *t, sp_int v) {
  size_t i = sp_iset_slot(t, v);
  if (t->used[i] != 1) return 0;
  t->used[i] = 2;
  return 1;
}
static int sp_iset_take_o(sp_iset *t, sp_oint o) {
  if (o.nil) { if (t->has_nil != 1) return 0; t->has_nil = 2; return 1; }
  return sp_iset_take(t, o.v);
}
static void sp_iset_free(sp_iset *t) { free(t->k); free(t->used); }
static void sp_iset_add_all(sp_iset *t, sp_IntArray *a) {
  if (SP_UNLIKELY(SP_MAY_NIL(a))) {
    for (sp_int i = 0; i < a->len; i++) {
      if (sp_IntArray_elem_nil(a, i)) t->has_nil = 1;
      else sp_iset_add(t, a->data[a->start + i]);
    }
  } else {
    const sp_int *d = a->data + a->start;
    for (sp_int i = 0; i < a->len; i++) sp_iset_add(t, d[i]);
  }
}
/* whether a set over one side beats scanning it once per element of the other */
static int sp_setop_hashes(sp_int scanned, sp_int probes) {
  return scanned > SP_SETOP_LINEAR && probes > SP_SETOP_LINEAR;
}
void sp_IntArray_uniq_bang(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");if (a->frozen) {sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}
  if(SP_UNLIKELY(a->nilbits)){
    if (a->len <= SP_SETOP_LINEAR) {
      sp_oint*p=ia_pack(a);sp_int w=0;
      for(sp_int i=0;i<a->len;i++){int dup=0;for(sp_int j=0;j<w;j++)if(ia_oeq(p[j],p[i])){dup=1;break;}if(!dup)p[w++]=p[i];}
      ia_unpack(a,p,w);
      return;
    }
    sp_iset t; sp_iset_init(&t, a->len);
    sp_int w = 0;
    for (sp_int i = 0; i < a->len; i++) {
      sp_oint o = sp_IntArray_oget(a, i);
      if (sp_iset_add_o(&t, o)) {
        a->data[a->start + w] = o.v;
        if (o.nil) SP_NILBIT_SET_A(a, a->start + w);
        else sp_nilbit_clr(a->nilbits, a->start + w);
        w++;
      }
    }
    sp_nilbits_clear_range(a->nilbits, a->start + w, a->start + a->len);
    if (!t.has_nil) sp_IntArray_drop_nilbits(a);
    sp_iset_free(&t);
    a->len = w;
    return;
  }
  sp_int *d = a->data + a->start, w = 0;
  if (a->len <= SP_SETOP_LINEAR) {
    for (sp_int i = 0; i < a->len; i++) {
      int dup = 0;
      for (sp_int j = 0; j < w && !dup; j++) dup = d[j] == d[i];
      if (!dup) d[w++] = d[i];
    }
  }
  else {
    sp_iset t; sp_iset_init(&t, a->len);
    for (sp_int i = 0; i < a->len; i++) if (sp_iset_add(&t, d[i])) d[w++] = d[i];
    sp_iset_free(&t);
  }
  a->len = w;
}
void sp_IntArray_shuffle_bang(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}if(SP_UNLIKELY(a->nilbits)){sp_oint*p=ia_pack(a);for(sp_int i=a->len-1;i>0;i--){sp_int j=sp_krand_below(i+1);sp_oint t=p[i];p[i]=p[j];p[j]=t;}ia_unpack(a,p,a->len);return;}for(sp_int i=a->len-1;i>0;i--){sp_int j=sp_krand_below(i+1);sp_int t=a->data[a->start+i];a->data[a->start+i]=a->data[a->start+j];a->data[a->start+j]=t;}}
sp_IntArray*sp_IntArray_shuffle(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle");sp_IntArray*b=sp_IntArray_dup(a);sp_IntArray_shuffle_bang(b);return b;}
/* Array#sample: nil for `[].sample`, as CRuby. Issue #536. */
sp_oint sp_IntArray_sample_o(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sample"); if (a->len<=0)return sp_oint_nil();return sp_IntArray_oget(a,sp_krand_below(a->len));}
/* Issue #745/#832: empty min/max answer nil; without the guard, the first
   read is uninitialized memory. A nil element beside a number has raised in
   sp_IntArray_nil_cmp_ck by now, so the nils met here are the whole array. */
sp_oint sp_IntArray_min_o(sp_IntArray*a){if (SP_UNLIKELY(!a)) sp_nil_recv("min"); if (a->len<=0)return sp_oint_nil();sp_int i=0;while(i<a->len&&sp_IntArray_elem_nil(a,i))i++;if(i>=a->len)return sp_oint_nil();sp_int m=a->data[a->start+i];for(;i<a->len;i++)if(a->data[a->start+i]<m)m=a->data[a->start+i];return sp_oint_of(m);}
sp_oint sp_IntArray_max_o(sp_IntArray*a){if (SP_UNLIKELY(!a)) sp_nil_recv("max"); if (a->len<=0)return sp_oint_nil();sp_int i=0;while(i<a->len&&sp_IntArray_elem_nil(a,i))i++;if(i>=a->len)return sp_oint_nil();sp_int m=a->data[a->start+i];for(;i<a->len;i++)if(a->data[a->start+i]>m)m=a->data[a->start+i];return sp_oint_of(m);}
sp_int sp_IntArray_sum(sp_IntArray*a,sp_int init){sp_int s=init;for(sp_int i=0;i<a->len;i++)s+=a->data[a->start+i];return s;}
/* include / index / rindex / delete look for a NUMBER: a nil element never
   matches one (its slot's 0 is not the value 0) */
sp_bool sp_IntArray_include(sp_IntArray*a,sp_int v){
  if (SP_UNLIKELY(!a)) sp_nil_recv("include?");
  sp_int n=a->len; const sp_int *d=a->data+a->start;
  if (SP_LIKELY(!a->nilbits)) { for(sp_int i=0;i<n;i++) if(d[i]==v) return TRUE; return FALSE; }
  for(sp_int i=0;i<n;i++) if(d[i]==v&&!sp_IntArray_elem_nil(a,i)) return TRUE;
  return FALSE;
}
sp_int sp_IntArray_index(sp_IntArray*a,sp_int v){
  sp_int n=a->len; const sp_int *d=a->data+a->start;
  if (SP_LIKELY(!a->nilbits)) { for(sp_int i=0;i<n;i++) if(d[i]==v) return i; return -1; }
  for(sp_int i=0;i<n;i++) if(d[i]==v&&!sp_IntArray_elem_nil(a,i)) return i;
  return -1;
}
sp_int sp_IntArray_rindex(sp_IntArray*a,sp_int v){
  const sp_int *d=a->data+a->start;
  if (SP_LIKELY(!a->nilbits)) { for(sp_int i=a->len-1;i>=0;i--) if(d[i]==v) return i; return -1; }
  for(sp_int i=a->len-1;i>=0;i--) if(d[i]==v&&!sp_IntArray_elem_nil(a,i)) return i;
  return -1;
}
sp_oint sp_IntArray_delete_at_o(sp_IntArray*a,sp_int i){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("delete_at");if(i<0)i+=a->len;if(i<0||i>=a->len)return sp_oint_nil();if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return sp_oint_nil();}sp_oint v=sp_IntArray_oget(a,i);if(i==0){if(SP_UNLIKELY(v.nil))sp_IntArray_clr_nil(a,a->start);a->start++;a->len--;return v;}sp_int tail=a->len-1-i;if(tail>0){memmove(a->data+a->start+i,a->data+a->start+i+1,sizeof(sp_int)*(size_t)tail);if(SP_UNLIKELY(a->nilbits)){sp_nilbit_clr(a->nilbits,a->start+i);SP_NILBITS_MOVE_A(a, a->cap, a->start+i+1, a->start+i, tail);}}else if(SP_UNLIKELY(v.nil)){sp_IntArray_clr_nil(a,a->start+i);}a->len--;return v;}
sp_oint sp_IntArray_delete_o(sp_IntArray*a,sp_int v){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("delete");if(a->frozen){if(sp_IntArray_index(a,v)>=0)sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return sp_oint_nil();}sp_int w=0;if(SP_UNLIKELY(a->nilbits)){sp_oint*p=ia_pack(a);for(sp_int i=0;i<a->len;i++)if(p[i].nil||p[i].v!=v)p[w++]=p[i];sp_int d=a->len-w;ia_unpack(a,p,w);return d>0?sp_oint_of(v):sp_oint_nil();}for(sp_int i=0;i<a->len;i++){if(a->data[a->start+i]!=v){a->data[a->start+w]=a->data[a->start+i];w++;}}sp_int d=a->len-w;a->len=w;return d>0?sp_oint_of(v):sp_oint_nil();}  /* CRuby: nil when absent */
sp_bool sp_IntArray_delete_nil(sp_IntArray*a){
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("delete");
  if (!a->nilbits) return FALSE;
  if (a->frozen) { if (!sp_IntArray_index_nil(a, 0).nil) sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY); return FALSE; }
  sp_int n = a->len, s = a->start;
  sp_int w = SP_INT_NILFREE_LEN(a);
  sp_int *d = a->data + s;
  const uint64_t *nb = a->nilbits;
  for (sp_int i = w; i < n; i++) {
    if (!sp_nilbit_get(nb, s + i)) {
      if (w != i) d[w] = d[i];
      w++;
    }
  }
  sp_bool ch = w != n;
  a->len = w;
  sp_IntArray_drop_nilbits(a);
  return ch;
}
/* Issue #788: clamp i so a very-negative index doesn't underflow past
   a->start and write into the array's GC header. */
void sp_IntArray_insert(sp_IntArray*a,sp_int i,sp_int v){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("insert");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}sp_int orig=i;if(i<0)i+=a->len+1;if(i<0)sp_raise_cls("IndexError",sp_sprintf("index %lld too small for array; minimum: %lld",(long long)orig,(long long)(-(a->len+1))));while(i>a->len)sp_IntArray_push_nil(a);/* CRuby pads with nils past the end */sp_IntArray_push(a,0);for(sp_int j=a->len-1;j>i;j--)a->data[a->start+j]=a->data[a->start+j-1];if(SP_UNLIKELY(a->nilbits))SP_NILBITS_MOVE_A(a, a->cap, a->start+i, a->start+i+1, a->len-1-i);a->data[a->start+i]=v;}
void sp_IntArray_insert_nil(sp_IntArray*a,sp_int i){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("insert");sp_int j=i<0?i+a->len+1:i;sp_IntArray_insert(a,i,0);if(a->frozen||j<0)return;if(!a->nilbits)SP_NILBITS_NEW_A(a);SP_NILBIT_SET_A(a, a->start+j);}
/* The set operations below hash past SP_SETOP_LINEAR elements, including
   nil-bearing arrays via sp_iset.has_nil. */
sp_IntArray*sp_IntArray_uniq(sp_IntArray*a){SP_GC_ROOT(a);sp_IntArray*b=sp_IntArray_new();SP_GC_ROOT(b);
  if (a->len > SP_SETOP_LINEAR) {
    sp_iset t; sp_iset_init(&t, a->len);
    if (SP_UNLIKELY(SP_MAY_NIL(a))) {
      for (sp_int i = 0; i < a->len; i++) { sp_oint o = sp_IntArray_oget(a, i); if (sp_iset_add_o(&t, o)) sp_IntArray_push_o(b, o); }
    } else {
      const sp_int *d = a->data + a->start;
      for (sp_int i = 0; i < a->len; i++) { if (sp_iset_add(&t, d[i])) sp_IntArray_push(b, d[i]); }
    }
    sp_iset_free(&t);
    return b;
  }
  if (SP_UNLIKELY(SP_MAY_NIL(a))) {for(sp_int i=0;i<a->len;i++){sp_oint o=sp_IntArray_oget(a,i);if(!ia_include_o(b,o))sp_IntArray_push_o(b,o);}return b;}
  for(sp_int i=0;i<a->len;i++){int found=0;for(sp_int j=0;j<b->len;j++){if(b->data[b->start+j]==a->data[a->start+i]){found=1;break;}}if(!found)sp_IntArray_push(b,a->data[a->start+i]);}
  return b;}
sp_IntArray*sp_IntArray_intersect(sp_IntArray*a,sp_IntArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_IntArray*r=sp_IntArray_new();SP_GC_ROOT(r);if(!a)return r;if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  if (sp_setop_hashes(b->len, a->len)) {
    sp_iset in_b; sp_iset_init(&in_b, b->len);
    sp_iset_add_all(&in_b, b);
    if (SP_UNLIKELY(SP_MAY_NIL(a))) {
      for (sp_int i = 0; i < a->len; i++) { sp_oint o = sp_IntArray_oget(a, i); if (sp_iset_take_o(&in_b, o)) sp_IntArray_push_o(r, o); }
    } else {
      const sp_int *d = a->data + a->start;
      for (sp_int i = 0; i < a->len; i++) { if (sp_iset_take(&in_b, d[i])) sp_IntArray_push(r, d[i]); }
    }
    sp_iset_free(&in_b);
    return r;
  }
  if (SP_UNLIKELY(SP_MAY_NIL(a) || SP_MAY_NIL(b))) {for(sp_int i=0;i<a->len;i++){sp_oint v=sp_IntArray_oget(a,i);if(ia_include_o(b,v)&&!ia_include_o(r,v))sp_IntArray_push_o(r,v);}return r;}
  for(sp_int i=0;i<a->len;i++){sp_int v=a->data[a->start+i];if(sp_IntArray_include(b,v)&&!sp_IntArray_include(r,v))sp_IntArray_push(r,v);}
  return r;}
sp_bool sp_IntArray_intersect_p(sp_IntArray*a,sp_IntArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);if (SP_UNLIKELY(!a)) sp_nil_recv("intersect?"); if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array"); if (a->len==0||b->len==0)return 0;
  if (SP_UNLIKELY(SP_MAY_NIL(a) || SP_MAY_NIL(b))) {
    sp_oint a0 = sp_IntArray_oget(a, 0), b0 = sp_IntArray_oget(b, 0);
    if (a0.nil == b0.nil && (a0.nil || a0.v == b0.v)) return 1;
  } else if (a->data[a->start] == b->data[b->start]) {
    return 1;
  }
  sp_IntArray *small = a->len <= b->len ? a : b;
  sp_IntArray *large = a->len <= b->len ? b : a;
  if (sp_setop_hashes(small->len, large->len)) {
    sp_iset s; sp_iset_init(&s, small->len); sp_iset_add_all(&s, small);
    sp_bool any = 0;
    if (SP_UNLIKELY(SP_MAY_NIL(large))) {
      for (sp_int i = 0; i < large->len && !any; i++) any = sp_iset_has_o(&s, sp_IntArray_oget(large, i));
    } else {
      const sp_int *d = large->data + large->start;
      for (sp_int i = 0; i < large->len && !any; i++) any = sp_iset_has(&s, d[i]);
    }
    sp_iset_free(&s);
    return any;
  }
  if (SP_UNLIKELY(SP_MAY_NIL(a) || SP_MAY_NIL(b))) {for(sp_int i=0;i<a->len;i++)if(ia_include_o(b,sp_IntArray_oget(a,i)))return 1;return 0;}
  for(sp_int i=0;i<a->len;i++)if(sp_IntArray_include(b,a->data[a->start+i]))return 1;return 0;}
sp_IntArray*sp_IntArray_union(sp_IntArray*a,sp_IntArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_IntArray*r=sp_IntArray_new();SP_GC_ROOT(r);if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  sp_int n = (a ? a->len : 0) + (b ? b->len : 0);
  if (n > SP_SETOP_LINEAR) {
    sp_iset seen; sp_iset_init(&seen, n);
    if (a) {
      if (SP_UNLIKELY(SP_MAY_NIL(a))) { for (sp_int i = 0; i < a->len; i++) { sp_oint o = sp_IntArray_oget(a, i); if (sp_iset_add_o(&seen, o)) sp_IntArray_push_o(r, o); } }
      else { const sp_int *d = a->data + a->start; for (sp_int i = 0; i < a->len; i++) if (sp_iset_add(&seen, d[i])) sp_IntArray_push(r, d[i]); }
    }
    if (b) {
      if (SP_UNLIKELY(SP_MAY_NIL(b))) { for (sp_int i = 0; i < b->len; i++) { sp_oint o = sp_IntArray_oget(b, i); if (sp_iset_add_o(&seen, o)) sp_IntArray_push_o(r, o); } }
      else { const sp_int *d = b->data + b->start; for (sp_int i = 0; i < b->len; i++) if (sp_iset_add(&seen, d[i])) sp_IntArray_push(r, d[i]); }
    }
    sp_iset_free(&seen);
    return r;
  }
  if (SP_UNLIKELY((a && SP_MAY_NIL(a)) || (b && SP_MAY_NIL(b)))) {if(a)for(sp_int i=0;i<a->len;i++){sp_oint v=sp_IntArray_oget(a,i);if(!ia_include_o(r,v))sp_IntArray_push_o(r,v);}if(b){for(sp_int i=0;i<b->len;i++){sp_oint v=sp_IntArray_oget(b,i);if(!ia_include_o(r,v))sp_IntArray_push_o(r,v);}}return r;}
  if(a)for(sp_int i=0;i<a->len;i++){sp_int v=a->data[a->start+i];if(!sp_IntArray_include(r,v))sp_IntArray_push(r,v);}if(b){for(sp_int i=0;i<b->len;i++){sp_int v=b->data[b->start+i];if(!sp_IntArray_include(r,v))sp_IntArray_push(r,v);}}
  return r;}
/* Array#- / Array#difference: keep every LHS element NOT in RHS,
   preserving the LHS's duplicates. `[1,1,2,3] - [3]` is `[1,1,2]`. */
sp_IntArray*sp_IntArray_difference(sp_IntArray*a,sp_IntArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_IntArray*r=sp_IntArray_new();SP_GC_ROOT(r);if (SP_UNLIKELY(!a)) sp_nil_recv("-");if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  if (sp_setop_hashes(b->len, a->len)) {
    sp_iset in_b; sp_iset_init(&in_b, b->len); sp_iset_add_all(&in_b, b);
    if (SP_UNLIKELY(SP_MAY_NIL(a))) {
      for (sp_int i = 0; i < a->len; i++) { sp_oint o = sp_IntArray_oget(a, i); if (!sp_iset_has_o(&in_b, o)) sp_IntArray_push_o(r, o); }
    } else {
      const sp_int *d = a->data + a->start;
      for (sp_int i = 0; i < a->len; i++) if (!sp_iset_has(&in_b, d[i])) sp_IntArray_push(r, d[i]);
    }
    sp_iset_free(&in_b);
    return r;
  }
  if (SP_UNLIKELY(SP_MAY_NIL(a) || SP_MAY_NIL(b))) {for(sp_int i=0;i<a->len;i++){sp_oint v=sp_IntArray_oget(a,i);if(!ia_include_o(b,v))sp_IntArray_push_o(r,v);}return r;}
  for(sp_int i=0;i<a->len;i++){sp_int v=a->data[a->start+i];if(!sp_IntArray_include(b,v))sp_IntArray_push(r,v);}
  return r;}
void sp_IntArray_unshift(sp_IntArray*a,sp_int v){
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("unshift");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY);return;}
  if(a->start>0){a->start--;a->data[a->start]=v;a->len++;return;}
  if(a->len>a->cap/2||a->len+1>a->cap)sp_IntArray_set_cap(a,a->cap*2+1);
  sp_int pad=(a->cap-a->len+1)/2;
  if(a->len>0){
    memmove(a->data+pad,a->data,sizeof(sp_int)*(size_t)a->len);
    if(SP_UNLIKELY(a->nilbits))SP_NILBITS_MOVE_A(a,a->cap,0,pad,a->len);
  }
  a->start=pad-1;
  a->data[a->start]=v;
  a->len++;
}
void sp_IntArray_unshift_nil(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("unshift");sp_IntArray_unshift(a,0);if(a->frozen)return;if(!a->nilbits)SP_NILBITS_NEW_A(a);SP_NILBIT_SET_A(a, a->start);}
/* Integers, Floats and nil contribute only ASCII bytes. A separator
   determines the result encoding only if it contributes a high byte. */
static const char *sp_numeric_join_result(const char *r, sp_int n, const char *sep) {
  if (n > 1 && sep && !sp_str_is_ascii7(sep) && !sp_bytes_all_ascii(sep, sp_str_byte_len(sep)))
    return sp_str_apply_encoding(r, sp_str_encoding_mode_of(sep));
  sp_str_mark_ascii7(r);
  return sp_str_apply_encoding(r, SP_STR_US_ASCII);
}
/* A nil element joins as nil.to_s, the empty string, the way the Array's
   inspect renders it as nil. Two-pass exact-size write into sp_str_alloc. */
const char*sp_IntArray_join(sp_IntArray*a,const char*sep){
  SP_GC_ROOT(a); SP_GC_ROOT_STR(sep);
  if (SP_UNLIKELY(!a)) sp_nil_recv("join");
  sp_int n = a->len;
  if (n == 0) return sp_numeric_join_result(sp_str_alloc(0), n, sep);
  size_t sl = sep ? sp_str_byte_len(sep) : 0;
  size_t total = 0;
  if (sl > 0 && n > 1) {
    if ((size_t)(n - 1) > SIZE_MAX / sl) sp_oom_die();
    total = (size_t)(n - 1) * sl;
  }
  const sp_int *d = a->data + a->start;
  if (SP_UNLIKELY(a->nilbits != NULL)) {
    for (sp_int i = 0; i < n; i++) {
      if (sp_IntArray_elem_nil(a, i)) continue;
      sp_int v = d[i];
      uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
      size_t nd = (size_t)sp_u64_ndigits(u) + (v < 0);
      if (total > SIZE_MAX - nd) sp_oom_die();
      total += nd;
    }
  } else {
    for (sp_int i = 0; i < n; i++) {
      sp_int v = d[i];
      uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
      size_t nd = (size_t)sp_u64_ndigits(u) + (v < 0);
      if (total > SIZE_MAX - nd) sp_oom_die();
      total += nd;
    }
  }
  char *r = sp_str_alloc(total);
  char *p = r;
  d = a->data + a->start;
  if (SP_UNLIKELY(a->nilbits != NULL)) {
    for (sp_int i = 0; i < n; i++) {
      if (i > 0 && sl > 0) { memcpy(p, sep, sl); p += sl; }
      if (!sp_IntArray_elem_nil(a, i)) p = sp_w_int(p, d[i]);
    }
  } else {
    for (sp_int i = 0; i < n; i++) {
      if (i > 0 && sl > 0) { memcpy(p, sep, sl); p += sl; }
      p = sp_w_int(p, d[i]);
    }
  }
  return sp_numeric_join_result(r, n, sep);
}
sp_bool sp_IntArray_eq(sp_IntArray*a,sp_IntArray*b){
  if(a==b)return TRUE;
  if(!a||!b)return FALSE;
  sp_int n=a->len;
  if(n!=b->len)return FALSE;
  if(n==0)return TRUE;
  const sp_int *da=a->data+a->start,*db=b->data+b->start;
  if(SP_LIKELY(!a->nilbits&&!b->nilbits))return memcmp(da,db,sizeof(sp_int)*(size_t)n)==0;
  for(sp_int i=0;i<n;i++){
    int an=sp_IntArray_elem_nil(a,i),bn=sp_IntArray_elem_nil(b,i);
    if(an!=bn)return FALSE;
    if(!an&&da[i]!=db[i])return FALSE;
  }
  return TRUE;
}
/* Array#<=> for IntArray. Lexicographic: per-element compare, shorter
   array sorts before longer if all common elements match
   (`[1,2] <=> [1,2,3] == -1`). NULL recv compares equal to NULL, lower
   than any non-NULL. */
sp_oint sp_IntArray_cmp_o(sp_IntArray*a,sp_IntArray*b){
  if(!a||!b)return sp_oint_of(a==b?0:(a?1:-1));
  if(a==b)return sp_oint_of(0);
  sp_int n=a->len<b->len?a->len:b->len;
  if(SP_LIKELY(!a->nilbits&&!b->nilbits)){
    const sp_int *da=a->data+a->start,*db=b->data+b->start;
    for(sp_int i=0;i<n;i++)if(da[i]!=db[i])return sp_oint_of(da[i]<db[i]?-1:1);
  }else{
    for(sp_int i=0;i<n;i++){sp_oint av=sp_IntArray_oget(a,i),bv=sp_IntArray_oget(b,i);if(av.nil||bv.nil){if(av.nil&&bv.nil)continue;return sp_oint_nil();}if(av.v<bv.v)return sp_oint_of(-1);if(av.v>bv.v)return sp_oint_of(1);}
  }
  if(a->len<b->len)return sp_oint_of(-1);
  if(a->len>b->len)return sp_oint_of(1);
  return sp_oint_of(0);
}

/* ============================ sp_FloatArray ============================ */
static void fa_bits_copy(sp_FloatArray*d,sp_int dpos,sp_FloatArray*s,sp_int spos,sp_int n){if(!s||!s->nilbits||!sp_nilbits_any(s->nilbits,spos,spos+n))return;if(!d->nilbits)SP_NILBITS_NEW_A(d);for(sp_int i=0;i<n;i++)if(sp_nilbit_get(s->nilbits,spos+i))SP_NILBIT_SET_A(d, dpos+i);}
static void fa_unpack(sp_FloatArray*a,sp_ofloat*p,sp_int n){if(a->nilbits)sp_nilbits_clear_range(a->nilbits,0,a->len);for(sp_int i=0;i<n;i++){a->data[i]=p[i].v;if(p[i].nil){if(!a->nilbits)SP_NILBITS_NEW_A(a);SP_NILBIT_SET_A(a, i);}}a->len=n;sp_pl_free(p);}
static int fa_feq(sp_float x,sp_float v){return x==v||(v!=v&&x!=x&&memcmp(&x,&v,sizeof v)==0);}   /* == with the NaN identity fallback (#3650) */
static int fa_oeq(sp_ofloat x,sp_ofloat y){return x.nil?y.nil:(!y.nil&&fa_feq(x.v,y.v));}
static sp_bool fa_include_o(sp_FloatArray*a,sp_ofloat o){return o.nil?sp_FloatArray_has_nil(a):sp_FloatArray_include(a,o.v);}
void sp_FloatArray_unshift(sp_FloatArray*a,sp_float v){
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("unshift");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return;}
  if(SP_LIKELY(!a->nilbits)){
    if(a->head>0){a->data--;a->head--;a->cap++;a->data[0]=v;a->len++;return;}
    if(a->len>=SP_ARY_MAX_SIZE)sp_ary_size_too_big();
    if(a->len>a->cap/2||a->len+1>a->cap)sp_FloatArray_set_cap(a,sp_array_grown_cap(a->cap));
    sp_int pad=(a->cap-a->len+1)/2;
    if(pad>INT32_MAX)pad=INT32_MAX;
    if(a->len>0)memmove(a->data+pad,a->data,sizeof(sp_float)*(size_t)a->len);
    sp_int shift=pad-1;
    a->data+=shift;
    a->cap-=shift;
    a->head=(int32_t)shift;
    a->data[0]=v;
    a->len++;
    return;
  }
  sp_FloatArray_push(a,0.0);
  if(a->len>1)memmove(&a->data[1],&a->data[0],(size_t)(a->len-1)*sizeof(sp_float));
  SP_NILBITS_MOVE_A(a, a->cap, 0, 1, a->len-1);
  a->data[0]=v;
}
void sp_FloatArray_unshift_nil(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("unshift");sp_FloatArray_unshift(a,0.0);if(a->frozen)return;if(!a->nilbits)SP_NILBITS_NEW_A(a);SP_NILBIT_SET_A(a, 0);}
/* CRuby's ruby_float_step_size: how many values beg.step(end, unit) yields,
   floored with an epsilon so float drift never drops or adds one. NaN
   anywhere answers NaN, which a `i < n` walk treats as none. */
sp_float sp_float_step_size(sp_float beg,sp_float end,sp_float unit,sp_int excl){
  if(isinf(unit))return unit>0?beg<=end:beg>=end;
  sp_float n=(end-beg)/unit;
  sp_float err=(fabs(beg)+fabs(end)+fabs(end-beg))/fabs(unit)*SP_FLT_EPSILON;
  if(err>0.5)err=0.5;
  if(excl){
    if(n<=0)return 0;
    n=(n<1)?0:floor(n-err);
    sp_float d=((n+1)*unit)+beg;
    if(beg<end){if(d<end)n++;}
    else if(beg>end){if(d>end)n++;}
  }
  else{
    if(n<0)return 0;
    n=floor(n+err);
    sp_float d=((n+1)*unit)+beg;
    if(beg<end){if(d<=end)n++;}
    else if(beg>end){if(d>=end)n++;}
  }
  return n+1;
}
/* (beg..end).step(step) / Float#step materialised as a FloatArray, following
   CRuby's ruby_float_step value for value. step==0 raises ArgumentError like
   CRuby. */
sp_FloatArray*sp_FloatArray_from_step(sp_float beg,sp_float end,sp_float step,sp_int excl){
  if(step==0.0)sp_raise_cls("ArgumentError","step can't be 0");
  /* CRuby rejects a NaN range bound at construction with this message. */
  if(isnan(beg)||isnan(end))sp_raise_cls("ArgumentError","bad value for range");
  sp_float n=sp_float_step_size(beg,end,step,excl);
  /* An infinite end (or an enormous span) drives n to infinity or past what can
     be materialised; CRuby loops forever there. Raise rather than exhaust
     memory. The 1<<30 cap matches sp_IntArray_from_range's sanity bound. */
  if(n>=(sp_float)(1LL<<30))sp_raise_cls("RangeError","range too large to materialize");
  sp_int cnt=(n>0.0)?(sp_int)n:0;
  sp_FloatArray*a=cnt>0?sp_FloatArray_new_cap(cnt):sp_FloatArray_new();
  for(sp_int i=0;i<cnt;i++)a->data[i]=sp_float_step_at(beg,end,step,i);
  a->len=cnt;
  return a;
}
/* (a NaN compares with no Float: CRuby's min and max raise from the
   comparison of the extreme so far with the element, naming the element) */
sp_ofloat sp_FloatArray_min_o(sp_FloatArray*a){if (SP_UNLIKELY(!a)) sp_nil_recv("min"); if (a->len==0)return sp_ofloat_nil();  /* CRuby: nil on empty (#4288) */ sp_int i=0;while(i<a->len&&sp_FloatArray_elem_nil(a,i))i++;if(i>=a->len)return sp_ofloat_nil();sp_float m=a->data[i];for(i++;i<a->len;i++){sp_float v=a->data[i];if(SP_UNLIKELY(isunordered(m,v))&&!sp_FloatArray_elem_nil(a,i))sp_raise_float_cmp(v);if(v<m)m=v;}return sp_ofloat_of(m);}
sp_ofloat sp_FloatArray_max_o(sp_FloatArray*a){if (SP_UNLIKELY(!a)) sp_nil_recv("max"); if (a->len==0)return sp_ofloat_nil();  /* CRuby: nil on empty (#4288) */ sp_int i=0;while(i<a->len&&sp_FloatArray_elem_nil(a,i))i++;if(i>=a->len)return sp_ofloat_nil();sp_float m=a->data[i];for(i++;i<a->len;i++){sp_float v=a->data[i];if(SP_UNLIKELY(isunordered(m,v))&&!sp_FloatArray_elem_nil(a,i))sp_raise_float_cmp(v);if(v>m)m=v;}return sp_ofloat_of(m);}
/* Array#sum for floats: Kahan-Babuska-Neumaier compensated summation,
   matching CRuby (float addition isn't associative, so a naive fold of
   [0.1,0.2,0.3] yields 0.6000000000000001 instead of 0.6). The step, with
   CRuby's NaN/Infinity arms, is sp_float_sum_step in sp_array.h -- shared with
   the boxed fold so the two cannot drift. */
sp_float sp_FloatArray_sum(sp_FloatArray*a,sp_float init){sp_float s=init,c=0.0;for(sp_int i=0;i<a->len;i++)sp_float_sum_step(&s,&c,a->data[i]);return a->len?s+c:init;}
void sp_FloatArray_replace(sp_FloatArray*dst,sp_FloatArray*src){if(dst->frozen){sp_raise_frozen_array_at(dst,SP_BUILTIN_FLT_ARRAY);return;}if(dst==src)return;dst->len=0;sp_FloatArray_drop_nilbits(dst);if(dst->head>0)SP_ARR_REBASE(dst);if(src->len>dst->cap)sp_FloatArray_set_cap(dst,src->len);memcpy(dst->data,src->data,sizeof(sp_float)*src->len);dst->len=src->len;fa_bits_copy(dst,0,src,0,src->len);}
/* a[start, len] / a[start..end] for FloatArray. Same negative-start and
   length-clamping semantics as sp_IntArray_slice. */
sp_FloatArray*sp_FloatArray_slice(sp_FloatArray*a,sp_int start,sp_int len){SP_GC_ROOT(a);if(start<0)start+=a->len;if(start<0)start=0;if(start>=a->len||len<=0)return sp_FloatArray_new();if(len>a->len-start)len=a->len-start;sp_FloatArray*b=sp_FloatArray_new_cap(len);memcpy(b->data,a->data+start,sizeof(sp_float)*(size_t)len);b->len=len;fa_bits_copy(b,0,a,start,len);return b;}
sp_FloatArray*sp_FloatArray_slice_range(sp_FloatArray*a,sp_int start,sp_int end_,sp_int excl){SP_GC_ROOT(a);if(end_<0)end_+=a->len;if(start<0)start+=a->len;if(start<0||start>a->len)return NULL;/* a start outside [-len, len] is nil (#4524); start == len is [] */sp_int n=end_-start+(excl?0:1);if(n<0)n=0;return sp_FloatArray_slice(a,start,n);}
void sp_FloatArray_reverse_bang(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("reverse!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return;}if(SP_UNLIKELY(a->nilbits)){sp_ofloat*p=fa_pack(a);for(sp_int i=0,j=a->len-1;i<j;i++,j--){sp_ofloat t=p[i];p[i]=p[j];p[j]=t;}fa_unpack(a,p,a->len);return;}for(sp_int i=0,j=a->len-1;i<j;i++,j--){sp_float t=a->data[i];a->data[i]=a->data[j];a->data[j]=t;}}
void sp_FloatArray_rotate_bang(sp_FloatArray*a,sp_int n){SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("rotate!");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return;}
  if(a->len<=0)return;
  n=((n%a->len)+a->len)%a->len;
  if(n==0)return;
  if(SP_UNLIKELY(a->nilbits)){sp_ofloat*p=fa_pack(a);sp_ofloat*q=(sp_ofloat*)sp_pl_alloc(sizeof(sp_ofloat)*(size_t)a->len);if(!q)sp_oom_die();for(sp_int i=0;i<a->len;i++)q[i]=p[(i+n)%a->len];sp_pl_free(p);fa_unpack(a,q,a->len);return;}
  sp_float*d=a->data;
  sp_int rest=a->len-n;
  sp_int keep=n<rest?n:rest;
  sp_float stackbuf[32];
  sp_float*t=keep<=32?stackbuf:(sp_float*)sp_pl_alloc(sizeof(sp_float)*(size_t)keep);
  if(!t)sp_oom_die();
  if(n<=rest){
    memcpy(t,d,sizeof(sp_float)*(size_t)n);
    memmove(d,d+n,sizeof(sp_float)*(size_t)rest);
    memcpy(d+rest,t,sizeof(sp_float)*(size_t)n);
  }
  else{
    memcpy(t,d+n,sizeof(sp_float)*(size_t)rest);
    memmove(d+rest,d,sizeof(sp_float)*(size_t)n);
    memcpy(d,t,sizeof(sp_float)*(size_t)rest);
  }
  if(t!=stackbuf)sp_pl_free(t);
}
static int _sp_float_cmp(const void*a,const void*b){sp_float va=*(const sp_float*)a,vb=*(const sp_float*)b;return(va>vb)-(va<vb);}
static int fa_sort_nils(sp_FloatArray*a){if(!a->nilbits)return 0;sp_FloatArray_nil_cmp_ck(a);return sp_FloatArray_has_nil(a);}
int sp_FloatArray_has_nan(sp_FloatArray*a){if(!a)return 0;for(sp_int i=0;i<a->len;i++)if(a->data[i]!=a->data[i]&&!sp_FloatArray_elem_nil(a,i))return 1;return 0;}
/* (a NaN compares with no Float, and CRuby's sort raises from the
   comparison: the general Array's sort raises it, naming the pair it
   met, as for a boxed Array of the same Floats) */
void sp_FloatArray_sort_bang(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sort!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return;}if(fa_sort_nils(a))return;if(SP_UNLIKELY(a->len>1&&sp_FloatArray_has_nan(a)))sp_PolyArray_sort_bang(sp_FloatArray_to_poly(a));sp_fsort(a->data,a->len);}
void sp_FloatArray_shuffle_bang(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return;}if(SP_UNLIKELY(a->nilbits)){sp_ofloat*p=fa_pack(a);for(sp_int i=a->len-1;i>0;i--){sp_int j=sp_krand_below(i+1);sp_ofloat t=p[i];p[i]=p[j];p[j]=t;}fa_unpack(a,p,a->len);return;}for(sp_int i=a->len-1;i>0;i--){sp_int j=sp_krand_below(i+1);sp_float t=a->data[i];a->data[i]=a->data[j];a->data[j]=t;}}
sp_FloatArray*sp_FloatArray_dup(sp_FloatArray*a){if(!a)return NULL;SP_GC_ROOT(a);sp_FloatArray*b=a->len>0?sp_FloatArray_new_cap(a->len):sp_FloatArray_new();if(a->len>0){memcpy(b->data,a->data,sizeof(sp_float)*(size_t)a->len);b->len=a->len;fa_bits_copy(b,0,a,0,a->len);}return b;}
sp_FloatArray*sp_FloatArray_sort(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sort");sp_FloatArray*b=sp_FloatArray_dup(a);sp_FloatArray_sort_bang(b);return b;}
sp_FloatArray*sp_FloatArray_shuffle(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle");sp_FloatArray*r=sp_FloatArray_dup(a);sp_FloatArray_shuffle_bang(r);return r;}
sp_ofloat sp_FloatArray_sample_o(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sample"); if (a->len<=0)return sp_ofloat_nil();return sp_FloatArray_oget(a,sp_krand_below(a->len));}
/* IEEE 754 == on sp_float: NaN never matches; +0.0 == -0.0 (diverges from Float#eql?). */
/* a NaN is not == to itself, but CRuby's identity fallback still finds the
   very same NaN in a container (#3650) */
sp_bool sp_FloatArray_include(sp_FloatArray*a,sp_float v){
  if (SP_UNLIKELY(!a)) sp_nil_recv("include?");
  sp_int n=a->len; const sp_float *d=a->data;
  if (SP_LIKELY(!a->nilbits && v == v)) { for(sp_int i=0;i<n;i++) if(d[i]==v) return TRUE; return FALSE; }
  for(sp_int i=0;i<n;i++) if(fa_feq(d[i],v)&&!sp_FloatArray_elem_nil(a,i)) return TRUE;
  return FALSE;
}
/* index/rindex/delete match the way sp_FloatArray_include just above does:
   == first, then the bit-pattern fallback so the Float::NAN constant finds
   itself (a computed NaN with the same bits over-matches identically).
   delete answers the deleted ELEMENT, last match, as CRuby does -- -0.0
   shows the difference -- and nil (an e never reassigned) when absent. */
sp_int sp_FloatArray_index(sp_FloatArray*a,sp_float v){
  if (SP_UNLIKELY(!a)) sp_nil_recv("index");
  sp_int n=a->len; const sp_float *d=a->data;
  if (SP_LIKELY(!a->nilbits && v == v)) { for(sp_int i=0;i<n;i++) if(d[i]==v) return i; return -1; }
  for(sp_int i=0;i<n;i++) if(fa_feq(d[i],v)&&!sp_FloatArray_elem_nil(a,i)) return i;
  return -1;
}
sp_int sp_FloatArray_rindex(sp_FloatArray*a,sp_float v){
  if (SP_UNLIKELY(!a)) sp_nil_recv("rindex");
  const sp_float *d=a->data;
  if (SP_LIKELY(!a->nilbits && v == v)) { for(sp_int i=a->len-1;i>=0;i--) if(d[i]==v) return i; return -1; }
  for(sp_int i=a->len-1;i>=0;i--) if(fa_feq(d[i],v)&&!sp_FloatArray_elem_nil(a,i)) return i;
  return -1;
}
sp_ofloat sp_FloatArray_delete_o(sp_FloatArray*a,sp_float v){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("delete");if(a->frozen){if(sp_FloatArray_index(a,v)>=0)sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY);return sp_ofloat_nil();}sp_int w=0;sp_ofloat e=sp_ofloat_nil();if(SP_UNLIKELY(a->nilbits)){sp_ofloat*p=fa_pack(a);for(sp_int i=0;i<a->len;i++){if(!p[i].nil&&fa_feq(p[i].v,v))e=p[i];else p[w++]=p[i];}fa_unpack(a,p,w);return e;}for(sp_int i=0;i<a->len;i++){sp_float x=a->data[i];if(fa_feq(x,v))e=sp_ofloat_of(x);else{a->data[w]=x;w++;}}a->len=w;return e;}
sp_bool sp_FloatArray_delete_nil(sp_FloatArray*a){
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("delete");
  if (!a->nilbits) return FALSE;
  if (a->frozen) { if (!sp_FloatArray_index_nil(a, 0).nil) sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY); return FALSE; }
  sp_int n = a->len;
  sp_int w = SP_FLOAT_NILFREE_LEN(a);
  sp_float *d = a->data;
  const uint64_t *nb = a->nilbits;
  for (sp_int i = w; i < n; i++) {
    if (!sp_nilbit_get(nb, i)) {
      if (w != i) d[w] = d[i];
      w++;
    }
  }
  sp_bool ch = w != n;
  a->len = w;
  sp_FloatArray_drop_nilbits(a);
  return ch;
}
/* Open-addressed set for FloatArray set operations, keyed by canonical IEEE-754
   bits (+0.0 and -0.0 both map to 0ULL; NaN preserves its exact bit pattern,
   matching fa_feq). Receiver elements are stored directly so [-0.0, 0.0].uniq
   keeps -0.0. */
typedef struct { uint64_t *k; unsigned char *used; size_t mask; int has_nil; } sp_fset;
static inline uint64_t sp_fset_key(sp_float v) {
  if (v == 0.0) return 0ULL;
  uint64_t u;
  SP_FLT_BITS(u, v);
  return u;
}
static void sp_fset_init(sp_fset *t, sp_int n) {
  if (n < 0 || (size_t)n > SIZE_MAX / (2 * sizeof(uint64_t))) sp_oom_die();
  size_t cap = 32;
  while (cap < (size_t)n * 2) {
    if (cap > SIZE_MAX / (2 * sizeof(uint64_t))) sp_oom_die();
    cap <<= 1;
  }
  t->k = (uint64_t *)malloc(cap * sizeof(uint64_t));
  t->used = (unsigned char *)calloc(cap, 1);
  if (!t->k || !t->used) sp_oom_die();
  t->mask = cap - 1;
  t->has_nil = 0;
}
static size_t sp_fset_slot(const sp_fset *t, uint64_t k) {
  uint64_t h = k;
  h ^= h >> 33;
  h *= 0xff51afd7ed558ccdULL;
  h ^= h >> 33;
  size_t i = (size_t)h & t->mask;
  while (t->used[i] && t->k[i] != k) i = (i + 1) & t->mask;
  return i;
}
static int sp_fset_add(sp_fset *t, sp_float v) {
  uint64_t k = sp_fset_key(v);
  size_t i = sp_fset_slot(t, k);
  if (t->used[i]) return 0;
  t->used[i] = 1;
  t->k[i] = k;
  return 1;
}
static int sp_fset_add_o(sp_fset *t, sp_ofloat o) {
  if (o.nil) { if (t->has_nil) return 0; t->has_nil = 1; return 1; }
  return sp_fset_add(t, o.v);
}
static int sp_fset_has(const sp_fset *t, sp_float v) { return t->used[sp_fset_slot(t, sp_fset_key(v))] != 0; }
static int sp_fset_has_o(const sp_fset *t, sp_ofloat o) { return o.nil ? (t->has_nil != 0) : sp_fset_has(t, o.v); }
static int sp_fset_take(sp_fset *t, sp_float v) {
  size_t i = sp_fset_slot(t, sp_fset_key(v));
  if (t->used[i] != 1) return 0;
  t->used[i] = 2;
  return 1;
}
static int sp_fset_take_o(sp_fset *t, sp_ofloat o) {
  if (o.nil) { if (t->has_nil != 1) return 0; t->has_nil = 2; return 1; }
  return sp_fset_take(t, o.v);
}
static void sp_fset_free(sp_fset *t) { free(t->k); free(t->used); }
static void sp_fset_add_all(sp_fset *t, sp_FloatArray *a) {
  if (SP_UNLIKELY(SP_MAY_NIL(a))) {
    for (sp_int i = 0; i < a->len; i++) {
      if (sp_FloatArray_elem_nil(a, i)) t->has_nil = 1;
      else sp_fset_add(t, a->data[i]);
    }
  } else {
    const sp_float *d = a->data;
    for (sp_int i = 0; i < a->len; i++) sp_fset_add(t, d[i]);
  }
}
sp_FloatArray*sp_FloatArray_intersect(sp_FloatArray*a,sp_FloatArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_FloatArray*r=sp_FloatArray_new();SP_GC_ROOT(r);if(!a)return r;if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  if (sp_setop_hashes(b->len, a->len)) {
    sp_fset in_b; sp_fset_init(&in_b, b->len); sp_fset_add_all(&in_b, b);
    if (SP_UNLIKELY(SP_MAY_NIL(a))) {
      for (sp_int i = 0; i < a->len; i++) { sp_ofloat o = sp_FloatArray_oget(a, i); if (sp_fset_take_o(&in_b, o)) sp_FloatArray_push_o(r, o); }
    } else {
      for (sp_int i = 0; i < a->len; i++) { sp_float v = a->data[i]; if (sp_fset_take(&in_b, v)) sp_FloatArray_push(r, v); }
    }
    sp_fset_free(&in_b);
    return r;
  }
  for(sp_int i=0;i<a->len;i++){sp_ofloat v=sp_FloatArray_oget(a,i);if(fa_include_o(b,v)&&!fa_include_o(r,v))sp_FloatArray_push_o(r,v);}return r;}
sp_bool sp_FloatArray_intersect_p(sp_FloatArray*a,sp_FloatArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);if (SP_UNLIKELY(!a)) sp_nil_recv("intersect?"); if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array"); if (a->len==0||b->len==0)return 0;
  if (SP_UNLIKELY(SP_MAY_NIL(a) || SP_MAY_NIL(b))) {
    sp_ofloat a0 = sp_FloatArray_oget(a, 0), b0 = sp_FloatArray_oget(b, 0);
    if (a0.nil == b0.nil && (a0.nil || a0.v == b0.v)) return 1;
  } else if (a->data[0] == b->data[0]) {
    return 1;
  }
  sp_FloatArray *small = a->len <= b->len ? a : b;
  sp_FloatArray *large = a->len <= b->len ? b : a;
  if (sp_setop_hashes(small->len, large->len)) {
    sp_fset s; sp_fset_init(&s, small->len); sp_fset_add_all(&s, small);
    sp_bool any = 0;
    if (SP_UNLIKELY(SP_MAY_NIL(large))) {
      for (sp_int i = 0; i < large->len && !any; i++) any = sp_fset_has_o(&s, sp_FloatArray_oget(large, i));
    } else {
      for (sp_int i = 0; i < large->len && !any; i++) any = sp_fset_has(&s, large->data[i]);
    }
    sp_fset_free(&s);
    return any;
  }
  for(sp_int i=0;i<a->len;i++)if(fa_include_o(b,sp_FloatArray_oget(a,i)))return 1;return 0;}
sp_FloatArray*sp_FloatArray_union(sp_FloatArray*a,sp_FloatArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_FloatArray*r=sp_FloatArray_new();SP_GC_ROOT(r);if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  sp_int n = (a ? a->len : 0) + (b ? b->len : 0);
  if (n > SP_SETOP_LINEAR) {
    sp_fset seen; sp_fset_init(&seen, n);
    if (a) {
      if (SP_UNLIKELY(SP_MAY_NIL(a))) { for (sp_int i = 0; i < a->len; i++) { sp_ofloat o = sp_FloatArray_oget(a, i); if (sp_fset_add_o(&seen, o)) sp_FloatArray_push_o(r, o); } }
      else { for (sp_int i = 0; i < a->len; i++) { sp_float v = a->data[i]; if (sp_fset_add(&seen, v)) sp_FloatArray_push(r, v); } }
    }
    if (b) {
      if (SP_UNLIKELY(SP_MAY_NIL(b))) { for (sp_int i = 0; i < b->len; i++) { sp_ofloat o = sp_FloatArray_oget(b, i); if (sp_fset_add_o(&seen, o)) sp_FloatArray_push_o(r, o); } }
      else { for (sp_int i = 0; i < b->len; i++) { sp_float v = b->data[i]; if (sp_fset_add(&seen, v)) sp_FloatArray_push(r, v); } }
    }
    sp_fset_free(&seen);
    return r;
  }
  if(a)for(sp_int i=0;i<a->len;i++){sp_ofloat v=sp_FloatArray_oget(a,i);if(!fa_include_o(r,v))sp_FloatArray_push_o(r,v);}if(b){for(sp_int i=0;i<b->len;i++){sp_ofloat v=sp_FloatArray_oget(b,i);if(!fa_include_o(r,v))sp_FloatArray_push_o(r,v);}}return r;}
sp_FloatArray*sp_FloatArray_difference(sp_FloatArray*a,sp_FloatArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_FloatArray*r=sp_FloatArray_new();SP_GC_ROOT(r);if (SP_UNLIKELY(!a)) sp_nil_recv("-");if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  if (sp_setop_hashes(b->len, a->len)) {
    sp_fset in_b; sp_fset_init(&in_b, b->len); sp_fset_add_all(&in_b, b);
    if (SP_UNLIKELY(SP_MAY_NIL(a))) {
      for (sp_int i = 0; i < a->len; i++) { sp_ofloat o = sp_FloatArray_oget(a, i); if (!sp_fset_has_o(&in_b, o)) sp_FloatArray_push_o(r, o); }
    } else {
      for (sp_int i = 0; i < a->len; i++) { sp_float v = a->data[i]; if (!sp_fset_has(&in_b, v)) sp_FloatArray_push(r, v); }
    }
    sp_fset_free(&in_b);
    return r;
  }
  for(sp_int i=0;i<a->len;i++){sp_ofloat v=sp_FloatArray_oget(a,i);if(!fa_include_o(b,v))sp_FloatArray_push_o(r,v);}return r;}
/* insert(i, v) on a Float array, as sp_IntArray_insert does on an Integer
   one: a negative index counts from past the end, and the gap before an index
   past the end is nil. */
void sp_FloatArray_insert(sp_FloatArray *a, sp_int i, sp_float v) {
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("insert");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY); return; }
  sp_int orig = i;
  if (i < 0) i += a->len + 1;
  if (i < 0)
    sp_raise_cls("IndexError", sp_sprintf("index %lld too small for array; minimum: %lld",
                                          (long long)orig, (long long)(-(a->len + 1))));
  while (i > a->len) sp_FloatArray_push_nil(a);
  sp_FloatArray_splice(a, i, 0, &v, 1);
}
void sp_FloatArray_insert_nil(sp_FloatArray *a, sp_int i) {
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("insert");
  sp_int j = i < 0 ? i + a->len + 1 : i;
  sp_FloatArray_insert(a, i, 0.0);
  if (a->frozen || j < 0) return;
  if (!a->nilbits) SP_NILBITS_NEW_A(a);
  SP_NILBIT_SET_A(a, j);
}
/* uniq! in place, matching elements the way sp_FloatArray_uniq does */
void sp_FloatArray_uniq_bang(sp_FloatArray *a) {
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY); return; }
  if (SP_UNLIKELY(a->nilbits)) {
    if (a->len <= SP_SETOP_LINEAR) {
      sp_ofloat *p = fa_pack(a); sp_int w = 0;
      for (sp_int i = 0; i < a->len; i++) { int dup = 0; for (sp_int j = 0; j < w && !dup; j++) dup = fa_oeq(p[j], p[i]); if (!dup) p[w++] = p[i]; }
      fa_unpack(a, p, w);
      return;
    }
    sp_fset t; sp_fset_init(&t, a->len);
    sp_int w = 0;
    for (sp_int i = 0; i < a->len; i++) {
      sp_ofloat o = sp_FloatArray_oget(a, i);
      if (sp_fset_add_o(&t, o)) {
        a->data[w] = o.v;
        if (o.nil) SP_NILBIT_SET_A(a, w);
        else sp_nilbit_clr(a->nilbits, w);
        w++;
      }
    }
    sp_nilbits_clear_range(a->nilbits, w, a->len);
    if (!t.has_nil) sp_FloatArray_drop_nilbits(a);
    sp_fset_free(&t);
    a->len = w;
    return;
  }
  sp_int w = 0;
  if (a->len <= SP_SETOP_LINEAR) {
    for (sp_int i = 0; i < a->len; i++) {
      sp_float v = a->data[i];
      int dup = 0;
      for (sp_int j = 0; j < w && !dup; j++)
        dup = fa_feq(a->data[j], v);
      if (!dup) a->data[w++] = v;
    }
  } else {
    sp_fset t; sp_fset_init(&t, a->len);
    for (sp_int i = 0; i < a->len; i++) {
      sp_float v = a->data[i];
      if (sp_fset_add(&t, v)) a->data[w++] = v;
    }
    sp_fset_free(&t);
  }
  a->len = w;
}
sp_FloatArray*sp_FloatArray_uniq(sp_FloatArray*a){SP_GC_ROOT(a);sp_FloatArray*b=sp_FloatArray_new();SP_GC_ROOT(b);if (SP_UNLIKELY(!a)) sp_nil_recv("uniq");
  if (a->len > SP_SETOP_LINEAR) {
    sp_fset t; sp_fset_init(&t, a->len);
    if (SP_UNLIKELY(SP_MAY_NIL(a))) {
      for (sp_int i = 0; i < a->len; i++) { sp_ofloat o = sp_FloatArray_oget(a, i); if (sp_fset_add_o(&t, o)) sp_FloatArray_push_o(b, o); }
    } else {
      for (sp_int i = 0; i < a->len; i++) { sp_float v = a->data[i]; if (sp_fset_add(&t, v)) sp_FloatArray_push(b, v); }
    }
    sp_fset_free(&t);
    return b;
  }
  for(sp_int i=0;i<a->len;i++){sp_ofloat v=sp_FloatArray_oget(a,i);if(!fa_include_o(b,v))sp_FloatArray_push_o(b,v);}return b;}

/* ============================= sp_PtrArray ============================ */
/* `Array#delete_at(i)` -- remove and return the element at index i.
   Negative indices count from the end; NULL when out of range. */
void*sp_PtrArray_delete_at(sp_PtrArray*a,sp_int i){if(i<0)i+=a->len;if(i<0||i>=a->len)return NULL;if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY);return NULL;}void*v=a->data[i];if(i==0&&SP_LIKELY(a->head<INT32_MAX)){a->data++;a->cap--;a->head++;a->len--;return v;}if(i+1<a->len)memmove(a->data+i,a->data+i+1,sizeof(void*)*(size_t)(a->len-1-i));a->len--;return v;}
void sp_PtrArray_reverse_bang(sp_PtrArray*a){for(sp_int i=0,j=a->len-1;i<j;i++,j--){void*t=a->data[i];a->data[i]=a->data[j];a->data[j]=t;}}
void sp_PtrArray_rotate_bang(sp_PtrArray*a,sp_int n){
  if (SP_UNLIKELY(!a)) sp_nil_recv("rotate!");
  if(a->len<=0)return;
  n=((n%a->len)+a->len)%a->len;
  if(n==0)return;
  void**d=a->data;
  sp_int rest=a->len-n;
  sp_int keep=n<rest?n:rest;
  void* stackbuf[32];
  void**t=keep<=32?stackbuf:(void**)sp_pl_alloc(sizeof(void*)*(size_t)keep);
  if(!t)sp_oom_die();
  if(n<=rest){
    memcpy(t,d,sizeof(void*)*(size_t)n);
    memmove(d,d+n,sizeof(void*)*(size_t)rest);
    memcpy(d+rest,t,sizeof(void*)*(size_t)n);
  }
  else{
    memcpy(t,d+n,sizeof(void*)*(size_t)rest);
    memmove(d+rest,d,sizeof(void*)*(size_t)n);
    memcpy(d,t,sizeof(void*)*(size_t)rest);
  }
  if(t!=stackbuf)sp_pl_free(t);
}
void sp_PtrArray_insert_n(sp_PtrArray *a, const char *name, sp_int i, void *const *v, sp_int n) {
  if (SP_UNLIKELY(!a)) sp_nil_recv(name);
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return; }
  sp_int pos = i;
  if (pos < 0) {
    pos += a->len + 1;
    if (pos < 0)
      sp_raise_cls("IndexError", sp_sprintf("index %lld too small for array; minimum: %lld",
                                            (long long)i, (long long)(-(a->len + 1))));
  }
  if (n <= 0) return;
  if (pos > SP_ARY_MAX_SIZE - n) sp_ary_size_too_big();
  sp_gc_wb((void *)a);
  /* the gap first, as pushes of nil; then room for the n values */
  while (a->len < pos) sp_PtrArray_push(a, NULL);
  for (sp_int k = 0; k < n; k++) sp_PtrArray_push(a, NULL);
  memmove(a->data + pos + n, a->data + pos, sizeof(void *) * (size_t)(a->len - n - pos));
  for (sp_int k = 0; k < n; k++) a->data[pos + k] = v[k];
}
sp_PtrArray*sp_PtrArray_dup(sp_PtrArray*a){if(!a)return NULL;SP_GC_ROOT(a);sp_PtrArray*b=a->len>0?sp_PtrArray_new_scan_cap(a->scan_elem,a->len):sp_PtrArray_new_scan(a->scan_elem);if(a->len>0){memcpy(b->data,a->data,sizeof(void*)*(size_t)a->len);b->len=a->len;}return b;}
sp_PtrArray*sp_PtrArray_slice(sp_PtrArray*a,sp_int start,sp_int len){SP_GC_ROOT(a);if(start<0)start+=a->len;if(start<0)start=0;if(start>=a->len||len<=0)return sp_PtrArray_new_scan(a->scan_elem);if(len>a->len-start)len=a->len-start;sp_PtrArray*b=sp_PtrArray_new_scan_cap(a->scan_elem,len);memcpy(b->data,a->data+start,sizeof(void*)*(size_t)len);b->len=len;return b;}
void sp_PtrArray_shuffle_bang(sp_PtrArray*a){SP_GC_ROOT(a);for(sp_int i=a->len-1;i>0;i--){sp_int j=sp_krand_below(i+1);void*t=a->data[i];a->data[i]=a->data[j];a->data[j]=t;}}
sp_PtrArray*sp_PtrArray_shuffle(sp_PtrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle");sp_PtrArray*b=sp_PtrArray_dup(a);sp_PtrArray_shuffle_bang(b);return b;}
void *sp_PtrArray_sample(sp_PtrArray*a){SP_GC_ROOT(a);if(a->len<=0)return NULL;return a->data[sp_krand_below(a->len)];}

/* ============================= sp_StrArray ============================ */
void sp_StrArray_replace(sp_StrArray*dst,sp_StrArray*src){if(dst->frozen){sp_raise_frozen_array_at(dst,SP_BUILTIN_STR_ARRAY);return;}if(dst==src)return; sp_gc_wb((void*)dst);dst->len=0;SP_ARR_REBASE(dst);if(src->len>dst->cap){sp_gc_hdr*h=(sp_gc_hdr*)((char*)dst-sizeof(sp_gc_hdr));void*nd;if(dst->data==dst->inline_data){nd=sp_pl_alloc(sizeof(sp_strelem)*src->len);if(!nd){perror("malloc");exit(1);}}
else{sp_gc_bytes_sub(sizeof(sp_strelem)*dst->cap);h->size-=sizeof(sp_strelem)*dst->cap;nd=sp_pl_realloc(dst->data,sizeof(sp_strelem)*src->len);if(!nd){perror("realloc");exit(1);}}dst->data=(sp_strelem*)nd;dst->cap=src->len;h->size+=sizeof(sp_strelem)*dst->cap;sp_gc_bytes_add(sizeof(sp_strelem)*dst->cap);}memcpy(dst->data,src->data,sizeof(sp_strelem)*src->len);dst->len=src->len;}
sp_strelem sp_StrArray_pop_e(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("pop"); if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return NULL;}if (a->len<=0)return NULL;return a->data[--a->len];}
sp_strelem sp_StrArray_shift_e(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shift"); if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return NULL;}if (a->len<=0)return NULL;sp_strelem v=a->data[0];if(SP_LIKELY(a->head<INT32_MAX)){a->data++;a->cap--;a->head++;a->len--;}else memmove(a->data,a->data+1,(size_t)(--a->len)*sizeof(sp_strelem));return v;}
/* a[start, len] / a[start..end] for StrArray. Same negative-start and
   length-clamping semantics as sp_IntArray_slice. */
sp_StrArray*sp_StrArray_slice(sp_StrArray*a,sp_int start,sp_int len){SP_GC_ROOT(a);if(start<0)start+=a->len;if(start<0)start=0;sp_StrArray*b=sp_StrArray_new();if(start>=a->len||len<=0)return b;if(len>a->len-start)len=a->len-start;sp_StrArray_ensure_cap(b,len);memcpy(b->data,a->data+start,sizeof(sp_strelem)*(size_t)len);b->len=len;return b;}
sp_StrArray*sp_StrArray_slice_range(sp_StrArray*a,sp_int start,sp_int end_,sp_int excl){SP_GC_ROOT(a);if(end_<0)end_+=a->len;if(start<0)start+=a->len;if(start<0||start>a->len)return NULL;/* a start outside [-len, len] is nil (#4524); start == len is [] */sp_int n=end_-start+(excl?0:1);if(n<0)n=0;return sp_StrArray_slice(a,start,n);}
void sp_StrArray_reverse_bang(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("reverse!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}for(sp_int i=0,j=a->len-1;i<j;i++,j--){sp_strelem t=a->data[i];a->data[i]=a->data[j];a->data[j]=t;}}
void sp_StrArray_rotate_bang(sp_StrArray*a,sp_int n){SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("rotate!");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}
  if(a->len<=0)return;
  n=((n%a->len)+a->len)%a->len;
  if(n==0)return;
  sp_strelem*d=a->data;
  sp_int rest=a->len-n;
  sp_int keep=n<rest?n:rest;
  sp_strelem stackbuf[32];
  sp_strelem*t=keep<=32?stackbuf:(sp_strelem*)sp_pl_alloc(sizeof(sp_strelem)*(size_t)keep);
  if(!t)sp_oom_die();
  if(n<=rest){
    memcpy(t,d,sizeof(sp_strelem)*(size_t)n);
    memmove(d,d+n,sizeof(sp_strelem)*(size_t)rest);
    memcpy(d+rest,t,sizeof(sp_strelem)*(size_t)n);
  }
  else{
    memcpy(t,d+n,sizeof(sp_strelem)*(size_t)rest);
    memmove(d+rest,d,sizeof(sp_strelem)*(size_t)n);
    memcpy(d,t,sizeof(sp_strelem)*(size_t)rest);
  }
  if(t!=stackbuf)sp_pl_free(t);
}
static void str_array_nil_cmp_ck(sp_StrArray *a);
void sp_StrArray_sort_bang(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sort!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}if(a->len<2)return;str_array_nil_cmp_ck(a);sp_ssort_core(a->data,a->len);}
/* The String side of the set operations' table (see sp_iset). `incl` picks
   the equality the operation always used: include?'s String equality
   (sp_str_eq: &, |, -, intersect?), or uniq's byte comparison. Under both,
   nil equals only nil, and equal Strings have equal bytes, so they meet in
   one hash chain. */
typedef struct { const char **k; unsigned char *used; size_t mask; int incl; } sp_sset;
static void sp_sset_init(sp_sset *t, sp_int n, int incl) {
  if (n < 0 || (size_t)n > SIZE_MAX / (2 * sizeof(const char *))) sp_oom_die();
  size_t cap = 32;
  while (cap < (size_t)n * 2) {
    if (cap > SIZE_MAX / (2 * sizeof(const char *))) sp_oom_die();
    cap <<= 1;
  }
  t->k = (const char **)malloc(cap * sizeof(const char *));
  t->used = (unsigned char *)calloc(cap, 1);
  if (!t->k || !t->used) sp_oom_die();
  t->mask = cap - 1;
  t->incl = incl;
}
static int sp_sset_eq(const sp_sset *t, const char *x, const char *y) {
  if (t->incl) return sp_str_eq(x, y);
  if (x == y) return 1;
  if (!x || !y) return 0;
  size_t lx = sp_str_byte_len(x), ly = sp_str_byte_len(y);
  if (lx != ly) return 0;
  if (lx > 0 && (x[0] != y[0] || (lx > 1 && memcmp(x + 1, y + 1, lx - 1) != 0))) return 0;
  int bx = sp_str_is_binary(x), by = sp_str_is_binary(y);
  return bx == by || sp_bytes_all_ascii(x, lx);
}
static size_t sp_sset_slot(const sp_sset *t, const char *v) {
  uint64_t h = sp_str_hash(v ? v : sp_str_empty);
  size_t i = (size_t)(h ^ (h >> 29)) & t->mask;
  while (t->used[i] && !sp_sset_eq(t, t->k[i], v)) i = (i + 1) & t->mask;
  return i;
}
static int sp_sset_add(sp_sset *t, const char *v) {
  size_t i = sp_sset_slot(t, v);
  if (t->used[i]) return 0;
  t->used[i] = 1;
  t->k[i] = v;
  return 1;
}
static int sp_sset_has(const sp_sset *t, const char *v) { return t->used[sp_sset_slot(t, v)] != 0; }
static int sp_sset_take(sp_sset *t, const char *v) {
  size_t i = sp_sset_slot(t, v);
  if (t->used[i] != 1) return 0;
  t->used[i] = 2;
  return 1;
}
static void sp_sset_free(sp_sset *t) { free(t->k); free(t->used); }
static void sp_sset_add_all(sp_sset *t, sp_StrArray *a) {
  for (sp_int i = 0; i < a->len; i++) sp_sset_add(t, SP_SEB(a->data[i]));
}
/* `eql?` of the elements that are a host's objects (sp_ext_sub_elem), where one of a equals one of b, or an earlier one of a */
static SP_NOINLINE void str_array_eql_ask(sp_StrArray *a, sp_StrArray *b) {
  if (!a) return;
  for (sp_int i = 0; i < a->len; i++) {
    const char *v = SP_SEB(a->data[i]);
    if (!v || !sp_str_fd_owner(v)) continue;
    const sp_StrArray *in = b ? b : a;
    for (sp_int j = 0; j < (b ? b->len : i); j++) {
      const char *w = SP_SEB(in->data[j]);
      if (w && w != v && !sp_str_cmp_bytes(w, v)) { sp_ext_sub_elem(v, "eql?"); break; }
    }
  }
}
static inline void str_array_eql_ck(sp_StrArray *a, sp_StrArray *b) {
  if (SP_UNLIKELY(sp_ext_sub_live)) str_array_eql_ask(a, b);
}
void sp_StrArray_uniq_bang(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");if (a->frozen) {sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}
  str_array_eql_ck(a, NULL);
  sp_strelem*d = a->data;
  sp_int w = 0;
  if (a->len <= SP_SETOP_LINEAR) {
    for (sp_int i = 0; i < a->len; i++) {
      int dup = 0;
      for (sp_int j = 0; j < w && !dup; j++) dup = d[j] == d[i] || (d[j] && d[i] && !sp_str_cmp_bytes(SP_SEB(d[j]), SP_SEB(d[i])));
      if (!dup) d[w++] = d[i];
    }
  }
  else {
    sp_sset t; sp_sset_init(&t, a->len, 0);
    for (sp_int i = 0; i < a->len; i++) if (sp_sset_add(&t, SP_SEB(d[i]))) d[w++] = d[i];
    sp_sset_free(&t);
  }
  a->len = w;
}
sp_StrArray*sp_StrArray_uniq(sp_StrArray*a){SP_GC_ROOT(a);sp_StrArray*b=sp_StrArray_new();if (SP_UNLIKELY(!a)) sp_nil_recv("uniq");
  str_array_eql_ck(a, NULL);
  if (a->len > SP_SETOP_LINEAR) {
    sp_sset t; sp_sset_init(&t, a->len, 0);
    for (sp_int i = 0; i < a->len; i++) if (sp_sset_add(&t, SP_SEB(a->data[i]))) sp_StrArray_push_e(b, a->data[i]);
    sp_sset_free(&t);
    return b;
  }
  for(sp_int i=0;i<a->len;i++){int found=0;for(sp_int j=0;j<b->len;j++){if(b->data[j]==a->data[i]||(b->data[j]&&a->data[i]&&!sp_str_cmp_bytes(SP_SEB(b->data[j]),SP_SEB(a->data[i])))){found=1;break;}}if(!found)sp_StrArray_push_e(b,a->data[i]);}return b;}
/* One part of a String array's join. `high` is set once the joined bytes are
   known to have a high byte: US-ASCII after UTF-8 then needs no scan of them. */
static inline int sp_join_step(int st, int *high, const char *acc, size_t acc_len, const char *part, size_t len, int mode) {
  if (st == mode || (*high && st == SP_STR_UTF8 && mode == SP_STR_US_ASCII) || sp_bytes_all_ascii(part, len)) return st;
  st = sp_str_enc_step(st, acc, acc_len, part, len, mode);
  *high = 1;
  return st;
}
/* byte_len for both the separator and each element: an embedded NUL is a byte
   of the string, and strlen stopped at it (the opportunistic NUL policy). Two-
   pass exact-size sp_str_alloc with sp_join_step. */
const char*sp_StrArray_join(sp_StrArray*a,const char*sep){
  SP_GC_ROOT(a); SP_GC_ROOT_STR(sep);
  if (!a) return sp_str_empty;
  sp_int n = a->len;
  if (n == 0) return sp_str_apply_encoding(sp_str_alloc(0), SP_STR_US_ASCII);
  size_t sl = sep ? sp_str_byte_len(sep) : 0;
  size_t total = 0;
  if (sl > 0 && n > 1) {
    if ((size_t)(n - 1) > SIZE_MAX / sl) sp_oom_die();
    total = (size_t)(n - 1) * sl;
  }
  for (sp_int i = 0; i < n; i++) {
    const char *e = SP_SEB(a->data[i]);
    if (e) {
      size_t el = sp_str_byte_len(e);
      if (total > SIZE_MAX - el) sp_oom_die();
      total += el;
    }
  }
  char *r = sp_str_alloc(total);
  const char *first = SP_SEB(a->data[0]);
  int st = first ? sp_str_encoding_mode_of(first) : SP_STR_US_ASCII;
  size_t off = 0;
  int sb = sep ? sp_str_encoding_mode_of(sep) : 0;
  int high = 0;
  for (sp_int i = 0; i < n; i++) {
    if (i > 0 && sl > 0) {
      memcpy(r + off, sep, sl);
      st = sp_join_step(st, &high, r, off, sep, sl, sb);
      off += sl;
    }
    const char *e = SP_SEB(a->data[i]);
    if (e) {
      size_t el = sp_str_byte_len(e);
      if (el > 0) {
        memcpy(r + off, e, el);
        st = sp_join_step(st, &high, r, off, e, el, sp_str_encoding_mode_of(e));
        off += el;
      }
    }
  }
  return sp_join_result(r, total, st);
}
/* An element is rooted as one (SP_GC_ROOT): it is the handle,
   which SP_GC_ROOT_STR read as bytes and kept nothing of, so the handle
   insert made for a new String was freed while the Array grew. */
sp_bool sp_StrArray_include_e(sp_StrArray*a,sp_strelem v){SP_GC_ROOT(a);SP_GC_ROOT(v);if (SP_UNLIKELY(!a)) sp_nil_recv("include?");for(sp_int i=0;i<a->len;i++)if(sp_str_eq(SP_SEB(a->data[i]),SP_SEB(v)))return TRUE;return FALSE;}
/* the same asked with bytes, which is not an element */
sp_bool sp_StrArray_include(sp_StrArray*a,const char*v){SP_GC_ROOT(a);SP_GC_ROOT_STR(v);if (SP_UNLIKELY(!a)) sp_nil_recv("include?");for(sp_int i=0;i<a->len;i++)if(sp_str_eq(SP_SEB(a->data[i]),v))return TRUE;return FALSE;}
sp_StrArray*sp_StrArray_intersect(sp_StrArray*a,sp_StrArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);sp_StrArray*r=sp_StrArray_new();SP_GC_ROOT(r);if(!a)return r;if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  str_array_eql_ck(a, b);
  if (sp_setop_hashes(b->len, a->len)) {
    sp_sset in_b; sp_sset_init(&in_b, b->len, 1);
    sp_sset_add_all(&in_b, b);
    for (sp_int i = 0; i < a->len; i++) { sp_strelem v=a->data[i]; if (sp_sset_take(&in_b, SP_SEB(v))) sp_StrArray_push_e(r, v); }
    sp_sset_free(&in_b);
    return r;
  }
  for(sp_int i=0;i<a->len;i++){sp_strelem v=a->data[i];if(sp_StrArray_include_e(b,v)&&!sp_StrArray_include_e(r,v))sp_StrArray_push_e(r,v);}return r;}
sp_bool sp_StrArray_intersect_p(sp_StrArray*a,sp_StrArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);if (SP_UNLIKELY(!a)) sp_nil_recv("intersect?"); if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array"); if (a->len==0||b->len==0)return 0;
  str_array_eql_ck(a, b);
  if (a->data[0] == b->data[0] || sp_str_eq(SP_SEB(a->data[0]), SP_SEB(b->data[0]))) return 1;
  sp_StrArray *small = a->len <= b->len ? a : b;
  sp_StrArray *large = a->len <= b->len ? b : a;
  if (sp_setop_hashes(small->len, large->len)) {
    sp_sset s; sp_sset_init(&s, small->len, 1); sp_sset_add_all(&s, small);
    sp_bool any = 0;
    for (sp_int i = 0; i < large->len && !any; i++) any = sp_sset_has(&s, SP_SEB(large->data[i]));
    sp_sset_free(&s);
    return any;
  }
  for(sp_int i=0;i<a->len;i++)if(sp_StrArray_include_e(b,a->data[i]))return 1;return 0;}
sp_StrArray*sp_StrArray_union(sp_StrArray*a,sp_StrArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");sp_StrArray*r=sp_StrArray_new();
  if (SP_UNLIKELY(sp_ext_sub_live)) { str_array_eql_ask(a, NULL); if (a) str_array_eql_ask(b, a); str_array_eql_ask(b, NULL); }
  sp_int n = (a ? a->len : 0) + (b ? b->len : 0);
  if (n > SP_SETOP_LINEAR) {
    sp_sset seen; sp_sset_init(&seen, n, 1);
    if (a) for (sp_int i = 0; i < a->len; i++) if (sp_sset_add(&seen, SP_SEB(a->data[i]))) sp_StrArray_push_e(r, a->data[i]);
    if (b) for (sp_int i = 0; i < b->len; i++) if (sp_sset_add(&seen, SP_SEB(b->data[i]))) sp_StrArray_push_e(r, b->data[i]);
    sp_sset_free(&seen);
    return r;
  }
  if(a)for(sp_int i=0;i<a->len;i++){sp_strelem v=a->data[i];if(!sp_StrArray_include_e(r,v))sp_StrArray_push_e(r,v);}if(b){for(sp_int i=0;i<b->len;i++){sp_strelem v=b->data[i];if(!sp_StrArray_include_e(r,v))sp_StrArray_push_e(r,v);}}return r;}
sp_StrArray*sp_StrArray_difference(sp_StrArray*a,sp_StrArray*b){SP_GC_ROOT(a);SP_GC_ROOT(b);if (SP_UNLIKELY(!a)) sp_nil_recv("-");if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");sp_StrArray*r=sp_StrArray_new();
  str_array_eql_ck(a, b);
  if (sp_setop_hashes(b->len, a->len)) {
    sp_sset in_b; sp_sset_init(&in_b, b->len, 1); sp_sset_add_all(&in_b, b);
    for (sp_int i = 0; i < a->len; i++) if (!sp_sset_has(&in_b, SP_SEB(a->data[i]))) sp_StrArray_push_e(r, a->data[i]);
    sp_sset_free(&in_b);
    return r;
  }
  for(sp_int i=0;i<a->len;i++){sp_strelem v=a->data[i];if(!sp_StrArray_include_e(b,v))sp_StrArray_push_e(r,v);}return r;}
int sp_StrArray_has_nil(sp_StrArray *a) {
  if (a) for (sp_int i = 0; i < a->len; i++) if (!a->data[i]) return 1;
  return 0;
}
/* A nil (a NULL handle) compares with no String: the ArgumentError sort, min
   and max raise, worded from the first nil and the first String in the order
   a left-to-right scan meets them. An Array of nils alone compares. */
static void str_array_nil_cmp_ck(sp_StrArray *a) {
  sp_int ni = 0, n = a->len;
  while (ni < n && a->data[ni]) ni++;
  if (SP_LIKELY(ni == n)) return;
  if (ni > 0) sp_raise_cls("ArgumentError", "comparison of String with nil failed");
  for (sp_int i = 1; i < n; i++)
    if (a->data[i]) sp_raise_cls("ArgumentError", "comparison of NilClass with String failed");
}
/* `[a, b].max`, a literal's, where each element but the first is the receiver of a `<=>` (CRuby compares the bytes for a
   call on any other Array of Strings) */
void sp_ext_sub_cmps(sp_StrArray *a) {
  if (SP_UNLIKELY(sp_ext_sub_live))
    for (sp_int i = 1; i < a->len; i++) sp_ext_sub_elem(SP_SEB(a->data[i]), "<=>");
}
/* min/max by String#<=> (byte comparison via strcmp); NULL (nil) when empty
   or all nil. */
sp_strelem sp_StrArray_min_e(sp_StrArray*a){if (SP_UNLIKELY(!a)) sp_nil_recv("min"); if (a->len<=0)return NULL;str_array_nil_cmp_ck(a);sp_strelem m=NULL;for(sp_int i=0;i<a->len;i++){sp_strelem x=a->data[i];if(x&&(!m||sp_str_cmp_bytes(SP_SEB(x),SP_SEB(m))<0))m=x;}return m;}
sp_strelem sp_StrArray_max_e(sp_StrArray*a){if (SP_UNLIKELY(!a)) sp_nil_recv("max"); if (a->len<=0)return NULL;str_array_nil_cmp_ck(a);sp_strelem m=NULL;for(sp_int i=0;i<a->len;i++){sp_strelem x=a->data[i];if(x&&(!m||sp_str_cmp_bytes(SP_SEB(x),SP_SEB(m))>0))m=x;}return m;}
sp_int sp_StrArray_index_e(sp_StrArray*a,sp_strelem v){SP_GC_ROOT(a);SP_GC_ROOT(v);for(sp_int i=0;i<a->len;i++)if(sp_str_eq(SP_SEB(a->data[i]),SP_SEB(v)))return i;return -1;}
sp_int sp_StrArray_rindex_e(sp_StrArray*a,sp_strelem v){SP_GC_ROOT(a);SP_GC_ROOT(v);for(sp_int i=a->len-1;i>=0;i--)if(sp_str_eq(SP_SEB(a->data[i]),SP_SEB(v)))return i;return -1;}
sp_StrArray*sp_StrArray_compact(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("compact");sp_int keep=0;for(sp_int i=0;i<a->len;i++)if(a->data[i]!=NULL)keep++;sp_StrArray*r=sp_StrArray_new();if(keep>0){sp_StrArray_ensure_cap(r,keep);sp_int w=0;for(sp_int i=0;i<a->len;i++)if(a->data[i]!=NULL)r->data[w++]=a->data[i];r->len=w;}return r;}
/* A scalar array cannot nest, but it can hold nil, so compact has to filter. */
sp_IntArray*sp_IntArray_compact(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("compact");if(!a->nilbits)return sp_IntArray_dup(a);sp_int keep=a->len-sp_IntArray_nil_count(a);sp_IntArray*r=keep>0?sp_IntArray_new_cap(keep):sp_IntArray_new();sp_int w=0;for(sp_int i=0;i<a->len;i++)if(!sp_IntArray_elem_nil(a,i))r->data[w++]=a->data[a->start+i];r->len=w;return r;}
sp_FloatArray*sp_FloatArray_compact(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("compact");if(!a->nilbits)return sp_FloatArray_dup(a);sp_int keep=a->len-sp_FloatArray_nil_count(a);sp_FloatArray*r=keep>0?sp_FloatArray_new_cap(keep):sp_FloatArray_new();sp_int w=0;for(sp_int i=0;i<a->len;i++)if(!sp_FloatArray_elem_nil(a,i))r->data[w++]=a->data[i];r->len=w;return r;}
/* compact! on one of those: the nils go in place, and the answer is whether
   any did (CRuby's self, or nil for a no-op). */
sp_bool sp_IntArray_compact_bang(sp_IntArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("compact!");if(a->frozen){sp_raise_frozen_array_at(a,SP_BUILTIN_INT_ARRAY);return FALSE;}return sp_IntArray_delete_nil(a);}
/* compact! on an Array of Strings, whose nil is a NULL element: drops them in
   place, TRUE when one was there (CRuby's self; FALSE its nil) */
sp_bool sp_StrArray_compact_bang(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("compact!");if(a->frozen){sp_raise_frozen_array_at(a,SP_BUILTIN_STR_ARRAY);return FALSE;}sp_int w=0;for(sp_int i=0;i<a->len;i++)if(a->data[i]!=NULL)a->data[w++]=a->data[i];sp_bool ch=w!=a->len;a->len=w;return ch;}
sp_bool sp_FloatArray_compact_bang(sp_FloatArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("compact!");if(a->frozen){sp_raise_frozen_array_at(a,SP_BUILTIN_FLT_ARRAY);return FALSE;}return sp_FloatArray_delete_nil(a);}
/* min, max, minmax and sort compare the elements pairwise, and nil compares
   with nothing but nil, so CRuby raises once one meets a number; an array of
   nils alone sorts and answers nil. The message names the pair the way a
   left-to-right scan meets it, which is Array#min's and #max's order (sort
   and the counted min(n)/max(n) may meet the pair the other way round).
   Reached through the nil_*_if_flagged wrappers in sp_array.h for an array
   that ever held a nil; each answers the array it was handed. */
sp_IntArray*sp_IntArray_nil_cmp_ck(sp_IntArray*a){if(!a||!a->nilbits)return a;sp_int ni=-1,vi=-1;for(sp_int i=0;i<a->len&&(ni<0||vi<0);i++){if(sp_IntArray_elem_nil(a,i)){if(ni<0)ni=i;}else if(vi<0)vi=i;}if(ni<0||vi<0)return a;if(ni<vi)sp_raise_cls("ArgumentError",sp_sprintf("comparison of NilClass with %lld failed",(long long)a->data[a->start+vi]));sp_raise_cls("ArgumentError","comparison of Integer with nil failed");return a;}
sp_FloatArray*sp_FloatArray_nil_cmp_ck(sp_FloatArray*a){if(!a||!a->nilbits)return a;sp_int ni=-1,vi=-1;for(sp_int i=0;i<a->len&&(ni<0||vi<0);i++){if(sp_FloatArray_elem_nil(a,i)){if(ni<0)ni=i;}else if(vi<0)vi=i;}if(ni<0||vi<0)return a;if(ni<vi)sp_raise_cls("ArgumentError",sp_sprintf("comparison of NilClass with %s failed",sp_float_to_s(a->data[vi])));sp_raise_cls("ArgumentError","comparison of Float with nil failed");return a;}
/* sum adds each element to the running total, and a nil is no addend: the
   TypeError names the total's class when the nil arrives -- the seed's before
   the first element (`float_seed`: a Float one), then the array's own, or
   Float once a Float seed has made it one. */
sp_IntArray*sp_IntArray_nil_sum_ck(sp_IntArray*a,int float_seed){if(!a||!a->nilbits)return a;for(sp_int i=0;i<a->len;i++)if(sp_IntArray_elem_nil(a,i))sp_raise_cls("TypeError",float_seed?"nil can't be coerced into Float":"nil can't be coerced into Integer");return a;}
sp_FloatArray*sp_FloatArray_nil_sum_ck(sp_FloatArray*a,int float_seed){if(!a||!a->nilbits)return a;for(sp_int i=0;i<a->len;i++)if(sp_FloatArray_elem_nil(a,i))sp_raise_cls("TypeError",(i>0||float_seed)?"nil can't be coerced into Float":"nil can't be coerced into Integer");return a;}
sp_strelem sp_StrArray_delete_at_e(sp_StrArray*a,sp_int i){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("delete_at");if(i<0)i+=a->len;if(i<0||i>=a->len)return NULL;if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return NULL;}sp_strelem v=a->data[i];if(i==0&&SP_LIKELY(a->head<INT32_MAX)){a->data++;a->cap--;a->head++;a->len--;return v;}if(i+1<a->len)memmove(a->data+i,a->data+i+1,sizeof(sp_strelem)*(size_t)(a->len-1-i));a->len--;return v;}
sp_strelem sp_StrArray_delete_e(sp_StrArray*a,sp_strelem v){SP_GC_ROOT(a);SP_GC_ROOT(v);if (SP_UNLIKELY(!a)) sp_nil_recv("delete");if(a->frozen){if(sp_StrArray_index_e(a,v)>=0)sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return NULL;}sp_int w=0;sp_strelem found=NULL;for(sp_int i=0;i<a->len;i++){if(!sp_str_eq(SP_SEB(a->data[i]),SP_SEB(v))){a->data[w]=a->data[i];w++;}
else{found=a->data[i];}}a->len=w;return found;}
void sp_StrArray_insert_e(sp_StrArray*a,sp_int i,sp_strelem v){
  if (SP_UNLIKELY(!a)) sp_nil_recv("insert");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}
  sp_int orig=i;
  if(i<0)i+=a->len+1;
  if(i<0)sp_raise_cls("IndexError",sp_sprintf("index %lld too small for array; minimum: %lld",(long long)orig,(long long)(-(a->len+1))));
  sp_gc_wb((void*)a);
  if(i==0){
    if(a->head>0){a->data--;a->head--;a->cap++;a->data[0]=v;a->len++;return;}
    if(a->len>=SP_ARY_MAX_SIZE)sp_ary_size_too_big();
    if(a->len>a->cap/2||a->len+1>a->cap)sp_StrArray_ensure_cap(a,sp_array_grown_cap(a->cap));
    sp_int pad=(a->cap-a->len+1)/2;
    if(pad>INT32_MAX)pad=INT32_MAX;
    if(a->len>0)memmove(a->data+pad,a->data,sizeof(sp_strelem)*(size_t)a->len);
    sp_int shift=pad-1;
    a->data+=shift;
    a->cap-=shift;
    a->head=(int32_t)shift;
    a->data[0]=v;
    a->len++;
    return;
  }
  if(i>a->len){
    if(i>=SP_ARY_MAX_SIZE)sp_ary_size_too_big();
    sp_StrArray_ensure_cap(a,i+1);
    for(sp_int k=a->len;k<i;k++)a->data[k]=NULL;
    a->data[i]=v;
    a->len=i+1;
    return;
  }
  if(a->len>=SP_ARY_MAX_SIZE)sp_ary_size_too_big();
  sp_StrArray_ensure_cap(a,a->len+1);
  if(i<a->len)memmove(a->data+i+1,a->data+i,sizeof(sp_strelem)*(size_t)(a->len-i));
  a->data[i]=v;
  a->len++;
}
void sp_StrArray_shuffle_bang(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle!");if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY);return;}for(sp_int i=a->len-1;i>0;i--){sp_int j=sp_krand_below(i+1);sp_strelem t=a->data[i];a->data[i]=a->data[j];a->data[j]=t;}}
static sp_StrArray*sp_StrArray_new_cap(sp_int n){
  sp_StrArray*r=sp_StrArray_new();
  if(n>r->cap){
    if((uintmax_t)n>SIZE_MAX/sizeof(sp_strelem))sp_oom_die();
    sp_strelem*nd=(sp_strelem*)sp_pl_alloc(sizeof(sp_strelem)*(size_t)n);
    if(!nd)sp_oom_die();
    r->data=nd;r->cap=n;
    sp_gc_hdr*h=(sp_gc_hdr*)((char*)r-sizeof(sp_gc_hdr));
    h->size+=sizeof(sp_strelem)*(size_t)n;
    sp_gc_bytes_add(sizeof(sp_strelem)*(size_t)n);
  }
  return r;
}
sp_StrArray*sp_StrArray_dup(sp_StrArray*a){if(!a)return NULL;SP_GC_ROOT(a);sp_StrArray*r=sp_StrArray_new_cap(a->len);if(a->len>0){memcpy(r->data,a->data,sizeof(sp_strelem)*(size_t)a->len);r->len=a->len;}return r;}
sp_StrArray*sp_StrArray_sort(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("sort");sp_StrArray*b=sp_StrArray_dup(a);sp_StrArray_sort_bang(b);return b;}
sp_StrArray*sp_StrArray_shuffle(sp_StrArray*a){SP_GC_ROOT(a);if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle");sp_StrArray*r=sp_StrArray_dup(a);sp_StrArray_shuffle_bang(r);return r;}
sp_strelem sp_StrArray_sample_e(sp_StrArray*a){SP_GC_ROOT(a);if(a->len<=0)return NULL;return a->data[sp_krand_below(a->len)];}

/* ============ poly/inspect-dependent array ops (display, concat, to_poly) ============ */
/* The members String#upto yields, in CRuby's rb_str_upto_each order of
   cases, each a fresh copy (the frozen begin is not handed out) passed to
   fn until it answers nonzero. */
void sp_str_upto_each(const char *s, const char *e, sp_int excl, int (*fn)(const char *, void *), void *arg) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(e);
  if (SP_UNLIKELY(!s)) sp_nil_recv("upto"); if (!e) return;
  size_t sl = sp_str_byte_len(s), el = sp_str_byte_len(e);
  int ascii = 1;
  for (size_t i = 0; i < sl; i++) if ((unsigned char)s[i] >= 0x80) ascii = 0;
  for (size_t i = 0; i < el; i++) if ((unsigned char)e[i] >= 0x80) ascii = 0;
  /* one ASCII character at each end: every byte between, so ("A".."c")
     holds the punctuation between "Z" and "a" */
  if (ascii && sl == 1 && el == 1) {
    int lim = (unsigned char)e[0] + (excl ? 0 : 1);
    for (int ch = (unsigned char)s[0]; ch < lim; ch++) {
      char one = (char)ch;
      if (fn(sp_str_from_bytes(&one, 1), arg)) return;
    }
    return;
  }
  /* two all-digit ends: the numbers between, zero-padded to the begin's
     width, so ("9".."11") holds "9", "10", "11" (#3549) and ("1".."010")
     stops at "10". Past 18 digits the succ walk below serves. */
  int digits = ascii && sl > 0 && el > 0 && sl <= 18 && el <= 18;
  for (size_t i = 0; digits && i < sl; i++) if (s[i] < '0' || s[i] > '9') digits = 0;
  for (size_t i = 0; digits && i < el; i++) if (e[i] < '0' || e[i] > '9') digits = 0;
  if (digits) {
    long long bi = strtoll(s, NULL, 10), ei = strtoll(e, NULL, 10);
    for (; excl ? bi < ei : bi <= ei; bi++) {
      char buf[32];
      int n = snprintf(buf, sizeof buf, "%.*lld", (int)sl, bi);
      if (fn(sp_str_from_bytes(buf, (size_t)n), arg)) return;
    }
    return;
  }
  /* otherwise String#succ from the begin up to the end, never past the
     end's length, so ("a".."bb") runs through "z" and on to "bb", and
     ("aa".."z") -- whose begin is the end's successor -- is empty */
  int cmp = sp_str_cmp_bytes(s, e);
  if (cmp > 0 || (excl && cmp == 0)) return;
  const char *after = sp_str_succ(e);
  SP_GC_ROOT_STR(after);
  /* `cur` walks the range via String#succ, allocating a fresh heap string each
     step; the next sp_str_alloc can trigger a GC that would sweep both the
     array under construction and the current (unrooted) succ string, so the
     strcpy read freed memory (#3152). Root the slot -- it tracks each succ
     reassignment. */
  const char *cur = s;
  SP_GC_ROOT_STR(cur);
  while (!sp_str_eq(cur, after)) {
    int last = !excl && sp_str_eq(cur, e);
    if (fn(sp_str_from_bytes(cur, sp_str_byte_len(cur)), arg)) return;
    if (last) return;
    cur = sp_str_succ(cur);
    if (excl && sp_str_eq(cur, e)) return;
    size_t cl = sp_str_byte_len(cur);
    if (cl > el || cl == 0) return;
  }
}
static int sp_str_upto_push(const char *m, void *arg) {
  sp_StrArray_push_e((sp_StrArray *)arg, sp_String_new_shared(m));
  return 0;
}
sp_StrArray *sp_StrArray_from_string_range(const char *s, const char *e, sp_int excl) {SP_GC_ROOT_STR(s);SP_GC_ROOT_STR(e);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  sp_str_upto_each(s, e, excl, sp_str_upto_push, a);
  return a;
}
const char*sp_IntArray_inspect(sp_IntArray*a){SP_GC_ROOT(a);return a?sp_inspect_container(sp_box_obj(a,SP_BUILTIN_INT_ARRAY)):"nil";}
const char*sp_FloatArray_inspect(sp_FloatArray*a){SP_GC_ROOT(a);return a?sp_inspect_container(sp_box_obj(a,SP_BUILTIN_FLT_ARRAY)):"nil";}
/* a nil element joins as "", as sp_IntArray_join's does */
const char*sp_FloatArray_join(sp_FloatArray*a,const char*sep){
  SP_GC_ROOT(a); SP_GC_ROOT_STR(sep);
  if (SP_UNLIKELY(!a)) sp_nil_recv("join");
  sp_int n = a->len;
  if (!n || (n == 1 && a->nilbits && sp_nilbit_get(a->nilbits, 0)))
    return sp_numeric_join_result(sp_str_alloc(0), n, sep);
  if (n == 1) return sp_numeric_join_result(sp_float_to_s(a->data[0]), n, sep);
  size_t sl = sep ? sp_str_byte_len(sep) : 0;
  int has_nil = a->nilbits != NULL;
  sp_int non_nil = has_nil ? n - sp_FloatArray_nil_count(a) : n;
  size_t sep_bytes = (sl > 0) ? ((size_t)(n - 1) <= SIZE_MAX / sl ? (size_t)(n - 1) * sl : SIZE_MAX) : 0;
  size_t flt_est = (size_t)non_nil <= SIZE_MAX / 12 ? (size_t)non_nil * 12 : SIZE_MAX;
  size_t cap = sep_bytes <= SIZE_MAX - flt_est ? sep_bytes + flt_est : SIZE_MAX;
  if (cap <= SIZE_MAX - 64) cap += 64;
  if (cap < 256) cap = 256;
  if (cap == SIZE_MAX) sp_oom_die();
  char *buf = (char *)sp_pl_alloc(cap);
  if (!buf) sp_oom_die();
  size_t len = 0;
  const sp_float *d = a->data;
  for (sp_int i = 0; i < n; i++) {
    if (i > 0 && sl > 0) {
      if (SP_UNLIKELY(sl > cap - len)) {
        if (sl > SIZE_MAX - len) { sp_pl_free(buf); sp_oom_die(); }
        size_t need = len + sl;
        while (cap < need) cap = cap <= SIZE_MAX / 2 ? cap * 2 : need;
        buf = (char *)sp_pl_realloc(buf, cap);
        if (!buf) sp_oom_die();
      }
      memcpy(buf + len, sep, sl);
      len += sl;
    }
    if (SP_UNLIKELY(has_nil && sp_nilbit_get(a->nilbits, i))) continue;
    if (SP_UNLIKELY(cap - len < 64)) {
      if (len > SIZE_MAX - 64) { sp_pl_free(buf); sp_oom_die(); }
      size_t need = len + 64;
      while (cap < need) cap = cap <= SIZE_MAX / 2 ? cap * 2 : need;
      buf = (char *)sp_pl_realloc(buf, cap);
      if (!buf) sp_oom_die();
    }
    len += sp_float_format(d[i], buf + len);
  }
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_pl_free(buf);
  return sp_numeric_join_result(r, n, sep);
}
/* Two nils are ==; a nil beside a number is not. */
sp_bool sp_FloatArray_eq(sp_FloatArray*a,sp_FloatArray*b){
  if(a==b)return TRUE;
  if(!a||!b)return FALSE;
  sp_int n=a->len;
  if(n!=b->len)return FALSE;
  const sp_float *da=a->data,*db=b->data;
  if(SP_LIKELY(!a->nilbits&&!b->nilbits)){
    for(sp_int i=0;i<n;i++)if(!fa_feq(da[i],db[i]))return FALSE;
    return TRUE;
  }
  for(sp_int i=0;i<n;i++){int an=sp_FloatArray_elem_nil(a,i),bn=sp_FloatArray_elem_nil(b,i);if(an!=bn)return FALSE;if(!an&&!fa_feq(da[i],db[i]))return FALSE;}
  return TRUE;
}
const char*sp_StrArray_inspect(sp_StrArray*a){SP_GC_ROOT(a);return a?sp_inspect_container(sp_box_obj(a,SP_BUILTIN_STR_ARRAY)):"nil";}
const char*sp_PtrArray_inspect(sp_PtrArray*a){if(!a)return SPL("nil");SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");sp_String_append(s,"#<Object>");}sp_String_append(s,"]");return sp_str_dup(s->data);}
/* Array#slice_before(delim): start a new chunk before each element == delim. */
sp_PtrArray*sp_IntArray_slice_before(sp_IntArray*a,sp_int d){SP_GC_ROOT(a);sp_PtrArray*out=sp_PtrArray_new();SP_GC_ROOT(out);if (SP_UNLIKELY(!a)) sp_nil_recv("slice_before");sp_IntArray*cur=sp_IntArray_new();SP_GC_ROOT(cur);for(sp_int i=0;i<a->len;i++){sp_oint e=sp_IntArray_oget(a,i);if(!e.nil&&e.v==d&&cur->len>0){sp_PtrArray_push(out,cur);cur=sp_IntArray_new();}sp_IntArray_push_o(cur,e);}if(cur->len>0)sp_PtrArray_push(out,cur);return out;}
/* Array#slice_after(delim): end a chunk after each element == delim. */
sp_PtrArray*sp_IntArray_slice_after(sp_IntArray*a,sp_int d){SP_GC_ROOT(a);sp_PtrArray*out=sp_PtrArray_new();SP_GC_ROOT(out);if (SP_UNLIKELY(!a)) sp_nil_recv("slice_after");sp_IntArray*cur=sp_IntArray_new();SP_GC_ROOT(cur);for(sp_int i=0;i<a->len;i++){sp_oint e=sp_IntArray_oget(a,i);sp_IntArray_push_o(cur,e);if(!e.nil&&e.v==d){sp_PtrArray_push(out,cur);cur=sp_IntArray_new();}}if(cur->len>0)sp_PtrArray_push(out,cur);return out;}
sp_PtrArray *sp_IntArray_product(sp_IntArray *a, sp_IntArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("product");
  if (!b || a->len == 0 || b->len == 0) return sp_PtrArray_new();
  if (a->len > SP_ARY_MAX_SIZE / b->len) sp_ary_size_too_big();
  sp_int total = a->len * b->len;
  sp_PtrArray *out = sp_PtrArray_new_cap(total);
  SP_GC_ROOT(out);
  int any_nil = SP_MAY_NIL(a) || SP_MAY_NIL(b);
  for (sp_int i = 0; i < a->len; i++) {
    sp_oint ai = any_nil ? sp_IntArray_oget(a, i) : sp_oint_of(a->data[a->start + i]);
    for (sp_int j = 0; j < b->len; j++) {
      sp_IntArray *pair = sp_IntArray_new_cap(2);
      if (SP_UNLIKELY(any_nil)) {
        sp_IntArray_push_o(pair, ai);   /* the rows carry the operands' nils */
        sp_IntArray_push_o(pair, sp_IntArray_oget(b, j));
      } else {
        pair->data[0] = ai.v;
        pair->data[1] = b->data[b->start + j];
        pair->len = 2;
      }
      sp_PtrArray_push(out, pair);
    }
  }
  return out;
}
const char*sp_PtrArray_str_join(sp_PtrArray*a,const char*sep){SP_GC_ROOT(a);SP_GC_ROOT_STR(sep);sp_int al=a->len;if(al==0)return sp_str_empty;size_t sl=strlen(sep),total=0;for(sp_int i=0;i<al;i++){if(i>0)total+=sl;sp_String*s=(sp_String*)a->data[i];if(s)total+=(size_t)s->len;}char*r=sp_str_alloc(total);size_t cur=0;for(sp_int i=0;i<al;i++){if(i>0){memcpy(r+cur,sep,sl);cur+=sl;}sp_String*s=(sp_String*)a->data[i];if(s&&s->len){memcpy(r+cur,s->data,(size_t)s->len);cur+=(size_t)s->len;}}return r;}
sp_RbVal sp_IntArray_index_poly(sp_IntArray *a, sp_int v)         {SP_GC_ROOT(a); sp_int n = sp_IntArray_index(a, v);   return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_IntArray_rindex_poly(sp_IntArray *a, sp_int v)        {SP_GC_ROOT(a); sp_int n = sp_IntArray_rindex(a, v);  return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_StrArray_index_poly_e(sp_StrArray *a, sp_strelem v)     {SP_GC_ROOT(a);SP_GC_ROOT(v); sp_int n = sp_StrArray_index_e(a, v);   return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_StrArray_rindex_poly_e(sp_StrArray *a, sp_strelem v)    {SP_GC_ROOT(a);SP_GC_ROOT(v); sp_int n = sp_StrArray_rindex_e(a, v);  return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_oint sp_IntArray_index_opt(sp_IntArray *a, sp_int v)          {SP_GC_ROOT(a); sp_int n = sp_IntArray_index(a, v);   return n < 0 ? sp_oint_nil() : sp_oint_of(n); }
sp_oint sp_IntArray_rindex_opt(sp_IntArray *a, sp_int v)         {SP_GC_ROOT(a); sp_int n = sp_IntArray_rindex(a, v);  return n < 0 ? sp_oint_nil() : sp_oint_of(n); }
/* index(nil) / rindex(nil): the first (last) nil element */
sp_oint sp_IntArray_index_nil(sp_IntArray *a, int rev)          { if (SP_UNLIKELY(!a)) sp_nil_recv(rev ? "rindex" : "index"); if (!a->nilbits) return sp_oint_nil(); if (rev) { for (sp_int i = a->len - 1; i >= 0; i--) if (sp_IntArray_elem_nil(a, i)) return sp_oint_of(i); } else { for (sp_int i = 0; i < a->len; i++) if (sp_IntArray_elem_nil(a, i)) return sp_oint_of(i); } return sp_oint_nil(); }
sp_oint sp_FloatArray_index_nil(sp_FloatArray *a, int rev)      { if (SP_UNLIKELY(!a)) sp_nil_recv(rev ? "rindex" : "index"); if (!a->nilbits) return sp_oint_nil(); if (rev) { for (sp_int i = a->len - 1; i >= 0; i--) if (sp_FloatArray_elem_nil(a, i)) return sp_oint_of(i); } else { for (sp_int i = 0; i < a->len; i++) if (sp_FloatArray_elem_nil(a, i)) return sp_oint_of(i); } return sp_oint_nil(); }
sp_RbVal sp_FloatArray_index_poly(sp_FloatArray *a, sp_float v)   {SP_GC_ROOT(a); sp_int n = sp_FloatArray_index(a, v);  return n < 0 ? sp_box_nil() : sp_box_int(n); }
sp_RbVal sp_FloatArray_rindex_poly(sp_FloatArray *a, sp_float v)  {SP_GC_ROOT(a); sp_int n = sp_FloatArray_rindex(a, v); return n < 0 ? sp_box_nil() : sp_box_int(n); }
/* A boxed needle compares only for a Float or Integer tag; every other tag
   misses, never riding a to-f coercion that would have parsed a String or
   interned a Symbol into a false hit -- and delete into a lost element.
   Bignum, Rational and Complex miss too, where CRuby's == can match: the
   family-wide trade, the Int arm fails the C build on the same shapes. A nil
   needle finds a nil element. */
sp_RbVal sp_FloatArray_index_key(sp_FloatArray *a, sp_RbVal v)  {SP_GC_ROOT(a); if (v.tag == SP_TAG_FLT) return sp_FloatArray_index_poly(a, v.v.f); if (v.tag == SP_TAG_INT) return sp_FloatArray_index_poly(a, (sp_float)v.v.i); if (v.tag == SP_TAG_NIL) return sp_box_oint(sp_FloatArray_index_nil(a, 0)); return sp_box_nil(); }
sp_RbVal sp_FloatArray_rindex_key(sp_FloatArray *a, sp_RbVal v) {SP_GC_ROOT(a); if (v.tag == SP_TAG_FLT) return sp_FloatArray_rindex_poly(a, v.v.f); if (v.tag == SP_TAG_INT) return sp_FloatArray_rindex_poly(a, (sp_float)v.v.i); if (v.tag == SP_TAG_NIL) return sp_box_oint(sp_FloatArray_index_nil(a, 1)); return sp_box_nil(); }
sp_ofloat sp_FloatArray_delete_key(sp_FloatArray *a, sp_RbVal v) {SP_GC_ROOT(a); if (v.tag == SP_TAG_FLT) return sp_FloatArray_delete_o(a, v.v.f); if (v.tag == SP_TAG_INT) return sp_FloatArray_delete_o(a, (sp_float)v.v.i); if (v.tag == SP_TAG_NIL) { sp_FloatArray_delete_nil(a); return sp_ofloat_nil(); } return sp_ofloat_nil(); }
/* An Integer Array's elements for an FFI :int_array (const int64_t *): its
   own storage where sp_int is 64 bits; on a 32-bit target a widened copy,
   made as sp_PolyArray_ffi_int_data makes its own (sp_gc_alloc_nogc). The
   cast handed the C side 32-bit elements read two at a time as one. */
const int64_t *sp_IntArray_ffi_data(sp_IntArray *a) {
  if (!a) return (const int64_t *)0;
  if (sizeof(sp_int) == sizeof(int64_t)) return (const int64_t *)(a->data + a->start);
  if (a->len <= 0) return (const int64_t *)0;
  SP_GC_ROOT(a);
  int64_t *buf = (int64_t *)sp_gc_alloc_nogc((size_t)a->len * sizeof(int64_t), NULL, NULL);
  for (sp_int i = 0; i < a->len; i++) buf[i] = (int64_t)a->data[a->start + i];
  return buf;
}
const double  *sp_FloatArray_ffi_data(sp_FloatArray *a) {
  if (!a) return (const double *)0;
  if (sizeof(sp_float) == sizeof(double)) return (const double *)a->data;
  if (a->len <= 0) return (const double *)0;   /* SP_USE_FLOAT32: :float_array is still a const double * */
  SP_GC_ROOT(a);
  double *buf = (double *)sp_gc_alloc_nogc((size_t)a->len * sizeof(double), NULL, NULL);
  for (sp_int i = 0; i < a->len; i++) buf[i] = (double)a->data[i];
  return buf;
}
sp_IntArray *sp_IntArray_concat(sp_IntArray *a, sp_IntArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("+");
  if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  sp_int al = a->len, bl = b->len;
  if (bl > SP_ARY_MAX_SIZE - al) sp_ary_size_too_big();
  sp_int n = al + bl;
  sp_IntArray *r = n > 0 ? sp_IntArray_new_cap(n) : sp_IntArray_new();
  if (al > 0) { memcpy(r->data, a->data + a->start, sizeof(sp_int) * (size_t)al); ia_bits_copy(r, 0, a, 0, al); }
  if (bl > 0) { memcpy(r->data + al, b->data + b->start, sizeof(sp_int) * (size_t)bl); ia_bits_copy(r, al, b, 0, bl); }
  r->len = n;
  return r;
}
sp_StrArray *sp_StrArray_concat(sp_StrArray *a, sp_StrArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("+");
  if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  sp_int al = a->len, bl = b->len;
  if (bl > SP_ARY_MAX_SIZE - al) sp_ary_size_too_big();
  sp_int n = al + bl;
  sp_StrArray *r = sp_StrArray_new();
  if (n > 0) {
    sp_StrArray_ensure_cap(r, n);
    if (al > 0) memcpy(r->data, a->data, sizeof(sp_strelem) * (size_t)al);
    if (bl > 0) memcpy(r->data + al, b->data, sizeof(sp_strelem) * (size_t)bl);
    r->len = n;
  }
  return r;
}
sp_FloatArray *sp_FloatArray_concat(sp_FloatArray *a, sp_FloatArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("+");
  if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  sp_int al = a->len, bl = b->len;
  if (bl > SP_ARY_MAX_SIZE - al) sp_ary_size_too_big();
  sp_int n = al + bl;
  sp_FloatArray *r = n > 0 ? sp_FloatArray_new_cap(n) : sp_FloatArray_new();
  if (al > 0) { memcpy(r->data, a->data, sizeof(sp_float) * (size_t)al); fa_bits_copy(r, 0, a, 0, al); }
  if (bl > 0) { memcpy(r->data + al, b->data, sizeof(sp_float) * (size_t)bl); fa_bits_copy(r, al, b, 0, bl); }
  r->len = n;
  return r;
}
/* A typed array widened whole into a poly one boxes its nil elements as nil,
   as sp_PolyArray_from_int_array does: once boxed as a number, nothing
   downstream -- a set operation, ==, a zip row -- can tell. */
sp_PolyArray *sp_IntArray_to_poly(sp_IntArray *a) {
  SP_GC_ROOT(a);
  if (!a || a->len == 0) return sp_PolyArray_new();
  sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
  for (sp_int i = 0; i < a->len; i++) r->data[i] = sp_IntArray_box_elem(a, i);
  r->len = a->len;
  return r;
}
sp_PolyArray *sp_StrArray_to_poly_fmt(sp_StrArray *a) {
  SP_GC_ROOT(a);
  if (!a || a->len == 0) return sp_PolyArray_new();
  sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
  for (sp_int i = 0; i < a->len; i++) r->data[i] = SP_SEBOX(a->data[i]);
  r->len = a->len;
  return r;
}
sp_PolyArray *sp_FloatArray_to_poly(sp_FloatArray *a) {
  SP_GC_ROOT(a);
  if (!a || a->len == 0) return sp_PolyArray_new();
  sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
  for (sp_int i = 0; i < a->len; i++) r->data[i] = sp_FloatArray_box_elem(a, i);
  r->len = a->len;
  return r;
}
sp_IntArray *sp_IntArray_slice_bang(sp_IntArray *a, sp_int from, sp_int n) {SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("slice!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY); return sp_IntArray_new(); }
  /* a start past the end (or before it after normalizing) is nil, not an
     empty slice: only start == len answers [] (#3607) */
  if (from < 0) from += a->len;
  if (from < 0 || from > a->len) return NULL;
  if (n < 0) return NULL;   /* slice!(start, -1) is nil, not an empty slice */
  if (n > a->len - from) n = a->len - from;
  sp_IntArray *r = n > 0 ? sp_IntArray_new_cap(n) : sp_IntArray_new();
  if (n > 0) {
    memcpy(r->data, a->data + a->start + from, sizeof(sp_int) * (size_t)n);
    ia_bits_copy(r, 0, a, from, n);
    r->len = n;
    if (from == 0) {
      if (SP_UNLIKELY(a->nilbits)) sp_nilbits_clear_range(a->nilbits, a->start, a->start + n);
      a->start += n;
      a->len -= n;
    } else {
      sp_int tail = a->len - from - n;
      if (tail > 0) memmove(a->data + a->start + from, a->data + a->start + from + n, sizeof(sp_int) * (size_t)tail);
      if (SP_UNLIKELY(a->nilbits)) {
        if (tail > 0) SP_NILBITS_MOVE_A(a, a->cap, a->start + from + n, a->start + from, tail);
        sp_nilbits_clear_range(a->nilbits, a->start + a->len - n, a->start + a->len);
      }
      a->len -= n;
    }
  }
  return r;
}
sp_FloatArray *sp_FloatArray_slice_bang(sp_FloatArray *a, sp_int from, sp_int n) {SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("slice!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY); return sp_FloatArray_new(); }
  /* a start past the end (or before it after normalizing) is nil, not an
     empty slice: only start == len answers [] (#3607) */
  if (from < 0) from += a->len;
  if (from < 0 || from > a->len) return NULL;
  if (n < 0) return NULL;   /* slice!(start, -1) is nil, not an empty slice */
  if (n > a->len - from) n = a->len - from;
  sp_FloatArray *r = n > 0 ? sp_FloatArray_new_cap(n) : sp_FloatArray_new();
  if (n > 0) {
    memcpy(r->data, a->data + from, sizeof(sp_float) * (size_t)n);
    fa_bits_copy(r, 0, a, from, n);
    r->len = n;
    if (from == 0 && !a->nilbits && SP_LIKELY(n <= (sp_int)(INT32_MAX - a->head))) {
      a->data += n;
      a->cap -= n;
      a->head += (int32_t)n;
      a->len -= n;
    } else {
      sp_int tail = a->len - from - n;
      if (tail > 0) memmove(a->data + from, a->data + from + n, sizeof(sp_float) * (size_t)tail);
      if (SP_UNLIKELY(a->nilbits)) {
        if (tail > 0) SP_NILBITS_MOVE_A(a, a->cap, from + n, from, tail);
        sp_nilbits_clear_range(a->nilbits, a->len - n, a->len);
      }
      a->len -= n;
    }
  }
  return r;
}
sp_StrArray *sp_StrArray_slice_bang(sp_StrArray *a, sp_int from, sp_int n) {SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("slice!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_STR_ARRAY); return sp_StrArray_new(); }
  /* a start past the end (or before it after normalizing) is nil, not an
     empty slice: only start == len answers [] (#3607) */
  if (from < 0) from += a->len;
  if (from < 0 || from > a->len) return NULL;
  if (n < 0) return NULL;   /* slice!(start, -1) is nil, not an empty slice */
  if (n > a->len - from) n = a->len - from;
  sp_StrArray *r = n > 0 ? sp_StrArray_new_cap(n) : sp_StrArray_new();
  if (n > 0) {
    memcpy(r->data, a->data + from, sizeof(sp_strelem) * (size_t)n);
    r->len = n;
    if (from == 0 && SP_LIKELY(n <= (sp_int)(INT32_MAX - a->head))) {
      a->data += n;
      a->cap -= n;
      a->head += (int32_t)n;
      a->len -= n;
    } else {
      sp_int tail = a->len - from - n;
      if (tail > 0) memmove(a->data + from, a->data + from + n, sizeof(sp_strelem) * (size_t)tail);
      a->len -= n;
    }
  }
  return r;
}
sp_PtrArray *sp_PtrArray_slice_bang(sp_PtrArray *a, sp_int from, sp_int n) {SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("slice!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return sp_PtrArray_new_scan(a->scan_elem); }
  /* a start past the end (or before it after normalizing) is nil, not an
     empty slice: only start == len answers [] (#3607) */
  if (from < 0) from += a->len;
  if (from < 0 || from > a->len) return NULL;
  if (n < 0) return NULL;   /* slice!(start, -1) is nil, not an empty slice */
  if (n > a->len - from) n = a->len - from;
  sp_PtrArray *r = n > 0 ? sp_PtrArray_new_scan_cap(a->scan_elem, n) : sp_PtrArray_new_scan(a->scan_elem);
  if (n > 0) {
    memcpy(r->data, a->data + from, sizeof(void *) * (size_t)n);
    r->len = n;
    if (from == 0 && SP_LIKELY(n <= (sp_int)(INT32_MAX - a->head))) {
      a->data += n;
      a->cap -= n;
      a->head += (int32_t)n;
      a->len -= n;
    } else {
      sp_int tail = a->len - from - n;
      if (tail > 0) memmove(a->data + from, a->data + from + n, sizeof(void *) * (size_t)tail);
      a->len -= n;
    }
  }
  return r;
}

/* ---- nil-bitmap and typed-array GC/cold helpers (declared in sp_array.h) ---- */

SP_NOINLINE SP_COLD uint64_t *sp_nilbits_new(void *owner, sp_int cap) {
  size_t nb = sp_nilbits_words(cap) * sizeof(uint64_t);
  uint64_t *b = (uint64_t *)sp_pl_zalloc(nb ? nb : sizeof(uint64_t));
  if (!b) sp_oom_die();
  { sp_gc_hdr *h = (sp_gc_hdr *)((char *)owner - sizeof(sp_gc_hdr)); h->size += nb; sp_gc_bytes_add(nb); }
  return b;
}

/* `cap` grew (or shrank) from oldcap to newcap: the bitmap follows, new words clear */
SP_NOINLINE SP_COLD uint64_t *sp_nilbits_resize(void *owner, uint64_t *b, sp_int oldcap, sp_int newcap) {
  size_t ow = sp_nilbits_words(oldcap), nw = sp_nilbits_words(newcap);
  if (ow == nw) return b;
  { sp_gc_hdr *h = (sp_gc_hdr *)((char *)owner - sizeof(sp_gc_hdr)); h->size -= ow * sizeof(uint64_t); sp_gc_bytes_sub(ow * sizeof(uint64_t)); }
  b = (uint64_t *)sp_pl_realloc(b, (nw ? nw : 1) * sizeof(uint64_t));
  if (!b) sp_oom_die();
  if (nw > ow) memset(b + ow, 0, (nw - ow) * sizeof(uint64_t));
  { sp_gc_hdr *h = (sp_gc_hdr *)((char *)owner - sizeof(sp_gc_hdr)); h->size += nw * sizeof(uint64_t); sp_gc_bytes_add(nw * sizeof(uint64_t)); }
  return b;
}

SP_NOINLINE SP_COLD void sp_nilbits_free(void *owner, uint64_t *b, sp_int cap) {
  size_t nb = sp_nilbits_words(cap) * sizeof(uint64_t);
  if (!b) return;
  if (owner) { sp_gc_hdr *h = (sp_gc_hdr *)((char *)owner - sizeof(sp_gc_hdr)); h->size -= nb; sp_gc_bytes_sub(nb); }
  sp_pl_free(b);
}

SP_NOINLINE SP_COLD sp_int sp_nilbits_next(const uint64_t *b, sp_int from, sp_int cap) {
  size_t nw = sp_nilbits_words(cap), w = (size_t)from >> 6;
  if (w >= nw) return -1;
  uint64_t m = b[w] & (~(uint64_t)0 << (from & 63));
  while (!m) { if (++w >= nw) return -1; m = b[w]; }
  return (sp_int)(w * 64 + (size_t)SP_CTZ64(m));
}

static inline uint64_t sp_nilbits_get_bits(const uint64_t *b, sp_int pos, int k) {
  size_t w = (size_t)pos >> 6;
  unsigned sh = (unsigned)(pos & 63);
  uint64_t v = b[w] >> sh;
  if (sh && (unsigned)k > 64u - sh) v |= b[w + 1] << (64u - sh);
  return k == 64 ? v : (v & (((uint64_t)1 << k) - 1));
}
static inline void sp_nilbits_put_bits(uint64_t *b, sp_int pos, int k, uint64_t v) {
  size_t w = (size_t)pos >> 6;
  unsigned sh = (unsigned)(pos & 63);
  uint64_t mask = k == 64 ? ~(uint64_t)0 : (((uint64_t)1 << k) - 1);
  v &= mask;
  b[w] = (b[w] & ~(mask << sh)) | (v << sh);
  if (sh && (unsigned)k > 64u - sh) {
    unsigned rsh = 64u - sh;
    b[w + 1] = (b[w + 1] & ~(mask >> rsh)) | (v >> rsh);
  }
}
SP_NOINLINE SP_COLD void sp_nilbits_move(uint64_t *b, sp_int cap, sp_int from, sp_int to, sp_int n) {
  (void)cap;
  if (from == to || n <= 0) return;
  if (to < from) {
    sp_int off = 0;
    while (off < n) {
      int k = n - off > 64 ? 64 : (int)(n - off);
      uint64_t v = sp_nilbits_get_bits(b, from + off, k);
      sp_nilbits_put_bits(b, to + off, k, v);
      off += k;
    }
    sp_int vac_lo = to + n > from ? to + n : from;
    sp_nilbits_clear_range(b, vac_lo, from + n);
  } else {
    sp_int rem = n;
    while (rem > 0) {
      int k = rem > 64 ? 64 : (int)rem;
      rem -= k;
      uint64_t v = sp_nilbits_get_bits(b, from + rem, k);
      sp_nilbits_put_bits(b, to + rem, k, v);
    }
    sp_int vac_hi = to < from + n ? to : from + n;
    sp_nilbits_clear_range(b, from, vac_hi);
  }
}

SP_NOINLINE SP_COLD uint32_t sp_nil_lo_next(const uint64_t *b, uint32_t lo, sp_int cap) {
  sp_int p = sp_nilbits_next(b, lo, cap);
  return p < 0 ? SP_NIL_LO_NONE : (uint64_t)p >= SP_NIL_LO_NONE ? SP_NIL_LO_NONE - 1 : (uint32_t)p;
}

static void sp_typed_fwd_drop(void *p);
void sp_IntArray_fin(void *p) {
  sp_IntArray *a = (sp_IntArray *)p;
  sp_typed_fwd_drop(p);
  sp_pl_free(a->data);
  sp_pl_free(a->nilbits);
}

SP_NOINLINE void sp_IntArray_set_cap(sp_IntArray *a, sp_int nc) {
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  sp_int oc = a->cap;
  if ((uintmax_t)nc > SIZE_MAX / sizeof(sp_int)) sp_oom_die();
  sp_gc_bytes_sub(sizeof(sp_int) * oc);
  h->size -= sizeof(sp_int) * oc;
  void *nd = sp_pl_realloc(a->data, sizeof(sp_int) * nc);
  if (!nd) sp_oom_die();
  a->data = (sp_int *)nd;
  a->cap = nc;
  h->size += sizeof(sp_int) * nc;
  sp_gc_bytes_add(sizeof(sp_int) * nc);
  if (SP_UNLIKELY(a->nilbits)) a->nilbits = sp_nilbits_resize(a, a->nilbits, oc, nc);
}

SP_NOINLINE void sp_IntArray_push_grow(sp_IntArray *a) {
  if (a->start > 0) {
    memmove(a->data, a->data + a->start, sizeof(sp_int) * a->len);
    if (SP_UNLIKELY(a->nilbits)) SP_NILBITS_MOVE_A(a, a->cap, a->start, 0, a->len);
    a->start = 0;
    if (a->cap - a->len >= a->len) return;
  }
  sp_IntArray_set_cap(a, sp_array_grown_cap(a->cap));
}

SP_COLD SP_NORETURN void sp_ary_size_too_big(void) {
  sp_raise_cls("ArgumentError", "array size too big");
}

static inline sp_int sp_arr_check_set_idx(sp_int i, sp_int len) {
  sp_int orig = i;
  if (i < 0) i += len;
  if (i < 0) sp_raise_cls("IndexError", sp_sprintf("index %lld too small for array; minimum: %lld",
                                                   (long long)orig, (long long)-len));
  return i;
}

#define SP_IA_OFF(a) ((a)->start)
#define SP_FA_OFF(a) ((sp_int)0)

/* Shared cold nil-bitmap & checked-read ops for sp_IntArray and sp_FloatArray. */
#define SP_DEFINE_SCALAR_COLD_OPS(T, E, OPT, ZERO, OFF) \
  SP_NOINLINE void T##_fresh_to(T *a, sp_int m, sp_int n) { \
    if (m > a->cap) { \
      sp_int c = a->cap * 2; \
      if (c < m) c = m; \
      if (c > n) c = n; \
      T##_set_cap(a, c); \
    } \
    a->len = m; \
  } \
  SP_COLD T *T##_new_nil(sp_int n) { \
    T *a = T##_new_fill(n, ZERO); \
    if (n > 0) { SP_NILBITS_NEW_A(a); SP_NILBITS_SET_RANGE_A(a, 0, n); } \
    return a; \
  } \
  SP_COLD void T##_drop_nilbits(T *a) { \
    if (a && a->nilbits) { sp_nilbits_free(a, a->nilbits, a->cap); a->nilbits = NULL; } \
  } \
  SP_NOINLINE SP_COLD void T##_clr_nil(T *a, sp_int pi) { \
    sp_nilbit_clr(a->nilbits, pi); \
    if ((uint64_t)pi >= a->nil_lo && !sp_nilbit_get(a->nilbits, a->nil_lo) && \
        (a->nil_lo = sp_nil_lo_up(a->nilbits, a->nil_lo, a->cap)) == SP_NIL_LO_NONE) \
      T##_drop_nilbits(a); \
  } \
  SP_NOINLINE SP_COLD OPT T##_take_cold(T *a, sp_int pi, E v) { \
    if (sp_nilbit_get(a->nilbits, pi)) { T##_clr_nil(a, pi); return OPT##_nil(); } \
    return OPT##_of(v); \
  } \
  SP_NOINLINE SP_COLD OPT T##_oget_slow(T *a, sp_int i) { \
    if (!a) return OPT##_nil(); \
    if (!((unsigned long long)i < (unsigned long long)a->len)) { \
      if (i < 0) i += a->len; \
      if (i < 0 || i >= a->len) return OPT##_nil(); \
    } \
    sp_int pi = OFF(a) + i; \
    E v = a->data[pi]; \
    if (a->nilbits && sp_nilbit_get(a->nilbits, pi)) return OPT##_nil(); \
    return OPT##_of(v); \
  } \
  SP_NOINLINE SP_COLD E T##_get_ck_slow(T *a, sp_int i, const char *op) { \
    return OPT##_val(T##_oget_slow(a, i), op); \
  } \
  SP_NOINLINE SP_COLD E T##_get_arg_slow(T *a, sp_int i) { \
    return OPT##_arg(T##_oget_slow(a, i)); \
  } \
  SP_NOINLINE SP_COLD E T##_get_opnd_slow(T *a, sp_int i) { \
    return OPT##_opnd(T##_oget_slow(a, i)); \
  } \
  SP_NOINLINE SP_COLD void T##_push_nil(T *a) { \
    T##_push(a, ZERO); \
    if (a->frozen) return; \
    if (!a->nilbits) SP_NILBITS_NEW_A(a); \
    SP_NILBIT_SET_A(a, OFF(a) + a->len - 1); \
  }

SP_DEFINE_SCALAR_COLD_OPS(sp_IntArray, sp_int, sp_oint, 0, SP_IA_OFF)

void sp_IntArray_set_slow(sp_IntArray *a, sp_int i, sp_int v) {
  if (i < 0) return;
  while (a->start + i >= a->cap) sp_IntArray_set_cap(a, a->cap * 2 + 1);
  if (i > a->len) {
    /* gap slots read as nil */
    if (!a->nilbits) SP_NILBITS_NEW_A(a);
    SP_NILBITS_SET_RANGE_A(a, a->start + a->len, a->start + i);
    while (i > a->len) { a->data[a->start + a->len] = 0; a->len++; }
  }
  if (i == a->len) a->len++;
  a->data[a->start + i] = v;
  if (SP_UNLIKELY(a->nilbits)) sp_nilbit_clr(a->nilbits, a->start + i);
}

SP_NOINLINE SP_COLD void sp_IntArray_set_cold(sp_IntArray *a, sp_int i, sp_int v) {
  if (!a) return;
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY); return; }
  i = sp_arr_check_set_idx(i, a->len);
  if (i < a->len) {
    a->data[a->start + i] = v;
    if (SP_UNLIKELY(a->nilbits)) sp_IntArray_clr_nil(a, a->start + i);
    return;
  }
  sp_IntArray_set_slow(a, i, v);
}

SP_NOINLINE SP_COLD void sp_IntArray_set_nil(sp_IntArray *a, sp_int i) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_INT_ARRAY); return; }
  i = sp_arr_check_set_idx(i, a->len);
  if (i >= a->len) sp_IntArray_set_slow(a, i, 0);
  else a->data[a->start + i] = 0;
  if (!a->nilbits) SP_NILBITS_NEW_A(a);
  SP_NILBIT_SET_A(a, a->start + i);
}

void sp_FloatArray_fin(void *p) {
  sp_FloatArray *a = (sp_FloatArray *)p;
  sp_typed_fwd_drop(p);
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  sp_gc_bytes_sub(sizeof(sp_float) * SP_ARR_BUF_CAP(a));
  h->size -= sizeof(sp_float) * SP_ARR_BUF_CAP(a);
  sp_pl_free(SP_ARR_BUF(a));
  sp_pl_free(a->nilbits);
}

SP_NOINLINE void sp_FloatArray_set_cap(sp_FloatArray *a, sp_int nc) {
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  sp_int bc = a->cap;
  if (a->head > 0) {
    SP_ARR_REBASE(a);
    if (nc <= a->cap) {
      if (SP_UNLIKELY(a->nilbits)) a->nilbits = sp_nilbits_resize(a, a->nilbits, bc, a->cap);
      return;
    }
  }
  sp_int oc = a->cap;
  if ((uintmax_t)nc > SIZE_MAX / sizeof(sp_float)) sp_oom_die();
  sp_gc_bytes_sub(sizeof(sp_float) * oc);
  h->size -= sizeof(sp_float) * oc;
  void *nd = sp_pl_realloc(a->data, sizeof(sp_float) * nc);
  if (!nd) sp_oom_die();
  a->data = (sp_float *)nd;
  a->cap = nc;
  h->size += sizeof(sp_float) * nc;
  sp_gc_bytes_add(sizeof(sp_float) * nc);
  if (SP_UNLIKELY(a->nilbits)) a->nilbits = sp_nilbits_resize(a, a->nilbits, bc, nc);
}

SP_DEFINE_SCALAR_COLD_OPS(sp_FloatArray, sp_float, sp_ofloat, 0.0, SP_FA_OFF)
#undef SP_DEFINE_SCALAR_COLD_OPS
#undef SP_IA_OFF
#undef SP_FA_OFF

SP_NOINLINE SP_COLD sp_ofloat sp_FloatArray_shift_cold(sp_FloatArray *a) {
  sp_ofloat r = (a->nilbits && sp_nilbit_get(a->nilbits, 0)) ? sp_ofloat_nil() : sp_ofloat_of(a->data[0]);
  if (a->len > 1) memmove(a->data, a->data + 1, sizeof(sp_float) * (size_t)(a->len - 1));
  if (a->nilbits) {
    if (a->len > 1) SP_NILBITS_MOVE_A(a, a->cap, 1, 0, a->len - 1);
    else sp_FloatArray_clr_nil(a, 0);
  }
  a->len--;
  return r;
}

SP_NOINLINE SP_COLD sp_ofloat sp_FloatArray_delete_at_cold(sp_FloatArray *a, sp_int i) {
  sp_ofloat r = sp_nilbit_get(a->nilbits, i) ? sp_ofloat_nil() : sp_ofloat_of(a->data[i]);
  if (i + 1 < a->len) {
    memmove(a->data + i, a->data + i + 1, sizeof(sp_float) * (size_t)(a->len - 1 - i));
    SP_NILBITS_MOVE_A(a, a->cap, i + 1, i, a->len - i - 1);
  } else {
    sp_FloatArray_clr_nil(a, i);
  }
  a->len--;
  return r;
}

SP_NOINLINE SP_COLD void sp_FloatArray_fill_to(sp_FloatArray *a, sp_int i) {
  if (i > a->len) { if (!a->nilbits) SP_NILBITS_NEW_A(a); SP_NILBITS_SET_RANGE_A(a, a->len, i); }
  while (i >= a->len) { a->data[a->len] = 0.0; a->len++; }
}

SP_NOINLINE SP_COLD void sp_FloatArray_set_cold(sp_FloatArray *a, sp_int i, sp_float v) {
  if (!a) return;
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY); return; }
  i = sp_arr_check_set_idx(i, a->len);
  while (i >= a->cap) sp_FloatArray_set_cap(a, a->cap * 2 + 1);
  if (i >= a->len) sp_FloatArray_fill_to(a, i);
  a->data[i] = v;
  if (SP_UNLIKELY(a->nilbits)) sp_FloatArray_clr_nil(a, i);
}

SP_NOINLINE SP_COLD void sp_FloatArray_set_nil(sp_FloatArray *a, sp_int i) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("[]=");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_FLT_ARRAY); return; }
  i = sp_arr_check_set_idx(i, a->len);
  while (i >= a->cap) sp_FloatArray_set_cap(a, a->cap * 2 + 1);
  if (i >= a->len) sp_FloatArray_fill_to(a, i);
  a->data[i] = 0.0;
  if (!a->nilbits) SP_NILBITS_NEW_A(a);
  SP_NILBIT_SET_A(a, i);
}

void sp_PtrArray_fin(void *p) {
  sp_PtrArray *a = (sp_PtrArray *)p;
  sp_typed_fwd_drop(p);
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  sp_gc_bytes_sub(sizeof(void *) * SP_ARR_BUF_CAP(a));
  h->size -= sizeof(void *) * SP_ARR_BUF_CAP(a);
  sp_pl_free(SP_ARR_BUF(a));
}

/* The general Array a typed array forwards to, by the typed array's address,
   and the scanner the typed array had: an open-addressed table, an entry
   from sp_arr_forward until the typed array's finalizer. (An entry whose
   array went without one is dead: an array made at that address has another
   scanner, and one that forwards takes the entry over.) Few arrays ever get
   here, and only their boxed readers look. */
#ifdef SP_THREADS
#include <pthread.h>
static pthread_mutex_t sp_fwd_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_FWD_LOCK()   sp_mutex_rt_lock(&sp_fwd_lock)
#define SP_FWD_UNLOCK() sp_mutex_rt_unlock(&sp_fwd_lock)
#else
#define SP_FWD_LOCK()   ((void)0)
#define SP_FWD_UNLOCK() ((void)0)
#endif
typedef struct { void *key, *val; void (*scan)(void *); } sp_fwd_ent;
static sp_fwd_ent *sp_fwd_tab;
static size_t sp_fwd_cap, sp_fwd_used;   /* used counts the dead keys too */
#define SP_FWD_DEAD ((void *)(uintptr_t)1)
static size_t sp_fwd_slot(void *p, size_t cap) { return (size_t)(((uintptr_t)p >> 4) * (uintptr_t)0x9E3779B97F4A7C15ull) & (cap - 1); }
static sp_fwd_ent sp_fwd_find(void *p) {
  sp_fwd_ent r = { NULL, NULL, NULL };
  SP_FWD_LOCK();
  if (sp_fwd_cap) {
    for (size_t i = sp_fwd_slot(p, sp_fwd_cap); sp_fwd_tab[i].key; i = (i + 1) & (sp_fwd_cap - 1))
      if (sp_fwd_tab[i].key == p) { r = sp_fwd_tab[i]; break; }
  }
  SP_FWD_UNLOCK();
  return r;
}
void *sp_typed_fwd_get(void *p) { return sp_fwd_find(p).val; }
/* (the class ids of the typed arrays are SP_BUILTIN_SYM_ARRAY .. -1: one
   compare turns away every other value) */
SP_NOINLINE sp_RbVal sp_arr_res_slow(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && (unsigned)(v.cls_id - SP_BUILTIN_SYM_ARRAY) < (unsigned)-SP_BUILTIN_SYM_ARRAY &&
      v.v.p && sp_typed_fwds(v.v.p)) {
    v.v.p = sp_typed_fwd_get(v.v.p); v.cls_id = SP_BUILTIN_POLY_ARRAY;
  }
  return v;
}
/* The typed array p forwards to pa from now on: the entry goes in before
   the scanner that looks it up, and the scanner before the caller's write
   barrier, which skips an object without one. */
int sp_arr_fwd_any;
void sp_typed_fwd_put(void *p, void *pa) {
  sp_arr_fwd_any = 1;
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)p - sizeof(sp_gc_hdr));
  SP_FWD_LOCK();
  if ((sp_fwd_used + 1) * 2 > sp_fwd_cap) {
    size_t nc = sp_fwd_cap ? sp_fwd_cap * 2 : 16, live = 0;
    sp_fwd_ent *nt = (sp_fwd_ent *)calloc(nc, sizeof *nt);
    if (!nt) sp_oom_die();
    for (size_t j = 0; j < sp_fwd_cap; j++) {
      if (!sp_fwd_tab[j].key || sp_fwd_tab[j].key == SP_FWD_DEAD) continue;
      size_t i = sp_fwd_slot(sp_fwd_tab[j].key, nc);
      while (nt[i].key) i = (i + 1) & (nc - 1);
      nt[i] = sp_fwd_tab[j];
      live++;
    }
    free(sp_fwd_tab);
    sp_fwd_tab = nt; sp_fwd_cap = nc; sp_fwd_used = live;
  }
  size_t i = sp_fwd_slot(p, sp_fwd_cap);
  while (sp_fwd_tab[i].key && sp_fwd_tab[i].key != p) i = (i + 1) & (sp_fwd_cap - 1);
  if (!sp_fwd_tab[i].key) sp_fwd_used++;
  sp_fwd_tab[i].key = p; sp_fwd_tab[i].val = pa; sp_fwd_tab[i].scan = h->scan;
  SP_FWD_UNLOCK();
  h->scan = sp_typed_fwd_scan;
}
/* (from the typed array's finalizer) */
static void sp_typed_fwd_drop(void *p) {
  if (!sp_typed_fwds(p)) return;
  SP_FWD_LOCK();
  if (sp_fwd_cap) {
    for (size_t i = sp_fwd_slot(p, sp_fwd_cap); sp_fwd_tab[i].key; i = (i + 1) & (sp_fwd_cap - 1))
      if (sp_fwd_tab[i].key == p) { sp_fwd_tab[i].key = SP_FWD_DEAD; sp_fwd_tab[i].val = NULL; break; }
  }
  SP_FWD_UNLOCK();
}
void sp_typed_fwd_scan(void *p) {
  sp_fwd_ent e = sp_fwd_find(p);
  sp_gc_mark(e.val);
  if (e.scan) e.scan(p);   /* the typed holder's elements */
}
void sp_PtrArray_gc_scan(void *p) {
  sp_PtrArray *a = (sp_PtrArray *)p;
  if (!a->scan_elem) return;
  for (sp_int i = 0; i < a->len; i++) {
    if (a->data[i]) a->scan_elem(a->data[i]);
  }
}

SP_NOINLINE void sp_PtrArray_push_grow(sp_PtrArray *a) {
  if (a->head > 0) {
    int room = a->head >= a->len;
    SP_ARR_REBASE(a);
    if (room) return;
  }
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  sp_gc_bytes_sub(sizeof(void *) * a->cap);
  h->size -= sizeof(void *) * a->cap;
  a->cap = sp_array_grown_cap(a->cap);
  void *nd = sp_pl_realloc(a->data, sizeof(void *) * a->cap);
  if (!nd) sp_oom_die();
  a->data = (void **)nd;
  h->size += sizeof(void *) * a->cap;
  sp_gc_bytes_add(sizeof(void *) * a->cap);
}

void sp_StrArray_fin(void *p) {
  sp_StrArray *a = (sp_StrArray *)p;
  sp_typed_fwd_drop(p);
  if (SP_ARR_BUF(a) != a->inline_data) {
    sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
    sp_gc_bytes_sub(sizeof(sp_strelem) * SP_ARR_BUF_CAP(a));
    h->size -= sizeof(sp_strelem) * SP_ARR_BUF_CAP(a);
    sp_pl_free(SP_ARR_BUF(a));
  }
}

void sp_StrArray_scan(void *p) {
  sp_StrArray *a = (sp_StrArray *)p;
  for (sp_int i = 0; i < a->len; i++) sp_strelem_mark(a->data[i]);
}

SP_NOINLINE void sp_StrArray_push_grow(sp_StrArray *a) {
  if (a->head > 0) {
    int room = a->head >= a->len;
    SP_ARR_REBASE(a);
    if (room) return;
  }
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)a - sizeof(sp_gc_hdr));
  sp_int nc = a->cap * 2 + 1;
  if (a->data == a->inline_data) {
    sp_strelem *nd = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * nc);
    if (!nd) sp_oom_die();
    memcpy(nd, a->data, sizeof(sp_strelem) * a->len);
    a->data = nd;
  }
  else {
    sp_gc_bytes_sub(sizeof(sp_strelem) * a->cap);
    h->size -= sizeof(sp_strelem) * a->cap;
    void *nd = sp_pl_realloc(a->data, sizeof(sp_strelem) * nc);
    if (!nd) sp_oom_die();
    a->data = (sp_strelem *)nd;
  }
  a->cap = nc;
  h->size += sizeof(sp_strelem) * a->cap;
  sp_gc_bytes_add(sizeof(sp_strelem) * a->cap);
}
