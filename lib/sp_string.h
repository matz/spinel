#ifndef SP_STRING_H
#define SP_STRING_H
/* sp_string.h -- the mutable-String builder (sp_String), shared so both the
   generated TU and cold lib C files (inspect helpers, ...) can build strings.

   The hot core -- construction, append, and the sp_fd_* buffer mechanics that
   sit on the string concat / interpolation path -- stays `static inline` here so
   every TU inlines it (no perf cost vs. living in spinel_rt.h). The rarely-used
   in-place mutators (prepend / insert / replace / dup) are cold, so they are
   compiled once into libspinel_rt.a (lib/sp_string.c). */
#include "sp_alloc.h"   /* sp_gc_alloc, sp_gc_bytes/hdr, sp_str_hdr, sp_str_byte_len, sp_raise_cls */
#include <string.h>

int sp_str_ascii_only(const char *s);

/* `binary` is the ASCII-8BIT tag, kept on the HANDLE: sp_fd_setup zeroes the
   payload header on every grow, so the tag has to be re-stamped after each
   mutation rather than living only in the bytes. A GC allocation is
   zeroed, so every other handle starts at 0 with no store. */
typedef struct sp_String_s sp_String;   /* the struct is in sp_types.h, beside sp_strelem */

/* The handle of a frozen literal's bytes s, or NULL for any other bytes */
static inline sp_String *sp_String_of_literal(const char *s) {
  if (!s || ((const unsigned char *)s)[-1] != SP_STR_MARKER_FROZEN) return NULL;
  const sp_str_hdr *h = ((const sp_str_hdr *)(s - 1)) - 1;
  /* a slab string's link is never written (its chunk's bitmaps hold what
     the link would): a frozen one keeps its slot's last occupant's first
     word there, which may be odd */
  if (sp_slab_owns(h)) return NULL;
  uintptr_t p = (uintptr_t)h->next;
  return p & 1 ? (sp_String *)(p - 1) : NULL;
}

/* Per-mutable-string freeze flag rides in the GC header alongside `marked`. */
static inline sp_bool sp_String_is_frozen(sp_String*s){if(!s)return TRUE;sp_gc_hdr*h=(sp_gc_hdr*)((char*)s-sizeof(sp_gc_hdr));return h->frozen;}
static inline sp_bool sp_String_is_immutable(sp_String *s) {
  return sp_String_is_frozen(s) || (s && s->temporarily_locked);
}
static inline sp_String*sp_String_freeze(sp_String*s){if(s){if(s->temporarily_locked)sp_raise_locked_str();sp_gc_hdr*h=(sp_gc_hdr*)((char*)s-sizeof(sp_gc_hdr));
#ifdef SP_THREADS
  SP_ATOMIC_FENCE(__ATOMIC_RELEASE);  /* the payload's last writes land before the frozen bit does */
#endif
  h->frozen=1;}return s;}

/* A mutable String's payload carries the same length-bearing sp_str_hdr that
   inline String views use, so an escaped const char* is binary-safe (the
   reader uses sp_str_byte_len, not strlen). Block layout:
   [sp_str_hdr][0xfd marker][data ...][NUL]. s->data points at `data`. The ctor
   and in-place mutators are also reached with bare C string literals (no marker
   byte), so they size their operand with strlen, not a [-1]-marker reader. */
#define SP_FD_HDR (sizeof(sp_str_hdr)+1)   /* header + marker byte */
#define SP_FD_OVH (sizeof(sp_str_hdr)+2)   /* header + marker + NUL terminator */
static inline char *sp_fd_base(const char *data){return (char*)data-SP_FD_HDR;}
/* A payload block, `bytes` long (cap + SP_FD_OVH), and its release; a large
   one is a mapping on macOS (sp_big_map, lib/sp_gc.h). */
static inline char *sp_fd_alloc(size_t bytes){
#ifdef SP_BIG_MAP_MIN
  if (bytes >= SP_BIG_MAP_MIN) { char *m = (char *)sp_big_map(bytes, 0); if (m) return m; }
#endif
  return (char *)malloc(bytes);
}
static inline void sp_fd_free(char *raw, size_t bytes){
#ifdef SP_BIG_MAP_MIN
  if (bytes >= SP_BIG_MAP_MIN && sp_big_unmap(raw)) return;
#else
  (void)bytes;
#endif
  free(raw);
}
/* The payload's `next` field points to the owning sp_String. A container
   holding the escaped `const char *` uses this link to mark the handle. Without it the mark reaches the bytes and
   stops, the handle goes unreferenced, and sp_String_fin frees the bytes the
   container still points at. sp_fd_own publishes it; every path that lays out
   a payload has to call it. */
static inline char *sp_fd_setup(char *raw){
  sp_str_hdr *h = (sp_str_hdr *)raw;
  h->next = NULL; h->size = 0; h->len = 0; h->hash = 0;
  char *body = (char *)(h + 1);
  body[0] = (char)SP_STR_MARKER_PAYLOAD;
  return body + 1;
}
static inline void sp_fd_own(sp_String *s){
  ((sp_str_hdr *)sp_fd_base(s->data))->next = (sp_str_hdr *)(void *)s;
}
static inline void sp_fd_publish(sp_String *s){
  sp_str_hdr *h = (sp_str_hdr *)sp_fd_base(s->data);
#ifdef SP_THREADS
  /* Another worker can set the flag while this worker still has an entry. */
  int was_ascii = 0;
#else
  int was_ascii = (sp_str_hdr_size_load(h) & SP_STR_SIZE_ASCII7) != 0;
#endif
  h->len = (uint32_t)s->len; sp_str_hash_word_store(h, 0);
  sp_str_fd_publish_flags(h, SP_EXPECT(s->binary != 0, 0));
  if (SP_UNLIKELY(!was_ascii)) sp_str_lcache_drop_only(s->data);
}
static inline int sp_fd_is_ascii7(const sp_String *s){
  return (sp_str_hdr_size_load((const sp_str_hdr *)sp_fd_base(s->data)) & SP_STR_SIZE_ASCII7) != 0;
}
static inline void sp_fd_mark_ascii7(sp_String *s){
  sp_str_hdr *h = (sp_str_hdr *)sp_fd_base(s->data);
#ifdef SP_THREADS
  uint32_t old = SP_ATOMIC_LOAD(&h->size, __ATOMIC_RELAXED);
  for (;;) {
    if (old & (SP_STR_SIZE_ASCII7 | SP_STR_SIZE_EXT_WRITABLE)) return;
    if (SP_ATOMIC_CAS(&h->size, &old, old | SP_STR_SIZE_ASCII7, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) return;
  }
#else
  if (!(h->size & SP_STR_SIZE_EXT_WRITABLE)) h->size |= SP_STR_SIZE_ASCII7;
#endif
}
static inline void sp_fd_sync_binary(sp_String *s){
  if (SP_UNLIKELY((int)s->binary != sp_str_is_binary(s->data))) {
    int a7 = (s->len == 0) || sp_fd_is_ascii7(s);
    if (!s->binary) sp_str_as_text(s->data);
    sp_fd_publish(s);
    if (a7) sp_fd_mark_ascii7(s);
  }
}
static inline int sp_bytes_all_ascii7_small(const char *t, size_t tl){
  for (size_t i = 0; i < tl; i++)
    if ((unsigned char)t[i] >= 0x80) return 0;
  return 1;
}
/* A handle whose payload sits inside its own GC object, right after the
   struct (sp_String_new_fresh): no malloc and no finalizer, which are most of
   what a handle costs to make and to collect. Its first growth moves the
   payload out (sp_fd_grow_inline, lib/sp_string.c), off the inlined path. */
static inline int sp_fd_is_inline(sp_String *s){return sp_fd_base(s->data)==(char*)(s+1);}
SP_COLD SP_NOINLINE int sp_fd_grow_inline(sp_String *s, int64_t need);
/* A large first append to an empty String usually copies a known size.
   When one append more than doubles the old capacity, leave an eighth
   spare for a suffix. Small or incremental appends keep doubling the
   requested size so a builder takes O(log n) copies. */
#define SP_FD_EXACT_MIN 1024
static inline int64_t sp_fd_grow_cap(const sp_String *s, int64_t need){
  if (need >= SP_FD_EXACT_MIN) {
    if (s->len == 0) return need + 16;
    if (need > s->cap * 2) return need + (need >> 3) + 16;
  }
  return (need * 2) + 16;
}
/* An outside payload a growth moved is not freed there: a view of its bytes
   may still be held (a root, a Hash key, a box), and the mark reads the
   owner link through it. sp_fd_retire marks it 0xf9 and keeps it until a
   full cycle's mark reaches no view of it (lib/sp_gc.c). */
void sp_fd_retire(char *base, size_t bytes);
/* The bytes the retired lists hold: GC.stat[:retired_bytes]. */
size_t sp_fd_retired_held(void);
/* The growth of a payload outside its handle: a fresh block, the old room
   copied, the old block retired. Only the test for room is inline, so an
   append does not carry the allocation (lib/sp_string.c). */
SP_COLD SP_NOINLINE int sp_fd_grow_outside(sp_String *s, int64_t need);
static inline int sp_fd_grow(sp_String *s, int64_t need){
  if (need < s->cap) return 1;
  if (SP_EXPECT(sp_fd_is_inline(s), 0)) return sp_fd_grow_inline(s, need);
  return sp_fd_grow_outside(s, need);
}
void sp_String_fin(void *p);
/* Build a handle over an explicit byte length. Everything the caller needs to
   read out of `s` must be read BEFORE this returns: the copy below happens
   ahead of sp_gc_alloc precisely because a collection there frees an `s` that
   this stack frame is the only anchor for (roots are explicit -- the C stack is
   not scanned), so `s` may be dangling by the time it comes back. */
static inline sp_String*sp_String_new_len_cap(const char*s,int64_t len,int64_t cap){
  char*raw=sp_fd_alloc(SP_FD_OVH+cap);
  char*data=sp_fd_setup(raw);
  memcpy(data,s,len);data[len]=0;
  sp_String*r=(sp_String*)sp_gc_alloc(sizeof(sp_String),sp_String_fin,NULL);
  r->len=len;r->cap=cap;r->data=data;r->binary=0;sp_fd_own(r);
  {sp_gc_hdr*h=(sp_gc_hdr*)((char*)r-sizeof(sp_gc_hdr));h->size+=r->cap+SP_FD_OVH;sp_gc_bytes_add(r->cap+SP_FD_OVH);}
  ((sp_str_hdr *)sp_fd_base(data))->len = (uint32_t)len;
  if(len==0)((sp_str_hdr *)sp_fd_base(data))->size = SP_STR_SIZE_ASCII7;
  return r;
}
/* A new String is born with room to grow: twice its bytes. */
static inline sp_String*sp_String_new_len(const char*s,int64_t len){return sp_String_new_len_cap(s,len,(len*2)+16);}
static inline sp_String*sp_String_new(const char*s){return sp_String_new_len(s,(int64_t)strlen(s));}
/* The empty String a String subclass instance starts with, inside the
   instance (a GC object whose finalizer is sp_String_fin): the handle's
   payload is malloc'd and linked back to the handle, which is the instance. */
static inline void sp_String_init_embedded(sp_String*r){
  int64_t cap=16;
  char*raw=(char*)malloc(SP_FD_OVH+cap);
  if(!raw)sp_oom_die();
  r->data=sp_fd_setup(raw);r->data[0]=0;r->len=0;r->cap=cap;r->binary=0;sp_fd_own(r);
  {sp_gc_hdr*h=(sp_gc_hdr*)((char*)r-sizeof(sp_gc_hdr));h->size+=r->cap+SP_FD_OVH;sp_gc_bytes_add(r->cap+SP_FD_OVH);}
  ((sp_str_hdr *)sp_fd_base(r->data))->size = SP_STR_SIZE_ASCII7;
}
/* The same over a payload inside the object, when it fits: for a String the
   handle is made for and nobody else holds, a literal or a temporary handed to
   a parameter that is the handle (#6179), made and dropped once per call. The
   bytes are read into a stack copy first, for the reason sp_String_new_len
   copies before it allocates. */
#define SP_FD_INLINE_MAX 192
static inline sp_String*sp_String_new_inline_cap(const char*s,int64_t len,int64_t cap){
  size_t sz=sizeof(sp_String)+SP_FD_OVH+(size_t)cap;
  if(sz>SP_FD_INLINE_MAX)return sp_String_new_len_cap(s,len,cap);
  char tmp[SP_FD_INLINE_MAX];
  memcpy(tmp,s,(size_t)len);
  sp_String*r=(sp_String*)sp_gc_alloc(sz,NULL,NULL);
  char*data=sp_fd_setup((char*)(r+1));
  memcpy(data,tmp,(size_t)len);data[len]=0;
  r->len=len;r->cap=cap;r->data=data;r->binary=0;sp_fd_own(r);
  ((sp_str_hdr *)sp_fd_base(data))->len = (uint32_t)len;
  if(len==0)((sp_str_hdr *)sp_fd_base(data))->size = SP_STR_SIZE_ASCII7;
  return r;
}
static inline sp_String*sp_String_new_inline_len(const char*s,int64_t len){
  return sp_String_new_inline_cap(s,len,(len*2)+16);
}
/* A copy of a known size (String#b): the bytes and their NUL, rounded to a
   word, as sp_str_dup sizes dup's copy; a small one still goes inside its
   handle. Its first growth doubles. */
static inline sp_String*sp_String_new_exact_len(const char*s,int64_t len){
  if(sizeof(sp_String)+SP_FD_OVH+(size_t)((len*2)+16)<=SP_FD_INLINE_MAX)return sp_String_new_inline_len(s,len);
  return sp_String_new_len_cap(s,len,(len+8)&~(int64_t)7);
}
/* Foreign code can lend static bytes or a pointer into a managed String.
   The inline constructor copies the bytes before allocating in either case. */
static inline sp_String *sp_String_from_cstr(const char *s) {
  return s ? sp_String_new_inline_len(s, (int64_t)strlen(s)) : NULL;
}
static inline sp_String *sp_String_from_cbinstr(const char *s, int len) {
  int64_t n = s && len > 0 ? len : 0;
  sp_String *value = sp_String_new_inline_len(s ? s : "", n);
  value->binary = 1;
  sp_fd_publish(value);
  if (n == 0) sp_fd_mark_ascii7(value);
  return value;
}

/* Shared append core: `tl` is the operand byte length (strlen for the
   bare-literal-safe entry, sp_str_byte_len for the binary one). */
/* the operand may be a view of this very payload (`s << s`, `s.replace(s)`):
   its offset survives the move a growth makes, its pointer does not */
static inline void sp_fd_append_encoded(sp_String*s,const char*t,int64_t tl,int binary){
  int64_t off=(uintptr_t)t>=(uintptr_t)s->data&&(uintptr_t)t<=(uintptr_t)(s->data+s->len)?(int64_t)(t-s->data):-1;
  if(!sp_fd_grow(s,s->len+tl))return;
  if(off>=0)t=s->data+off;
  /* Commit the encoding only once the bytes fit. A failed growth
     leaves both the existing bytes and their encoding unchanged. */
  if(binary>=0){
    s->ascii_name=0;
    s->binary=(unsigned)binary;
    if(!binary)sp_str_as_text(s->data);
  }
  memmove(s->data+s->len,t,(size_t)tl);s->len+=tl;s->data[s->len]=0;sp_fd_publish(s);
}
static inline void sp_fd_append_len(sp_String*s,const char*t,int64_t tl){
  sp_fd_append_encoded(s,t,tl,-1);
}
static inline void sp_String_append(sp_String*s,const char*t){if (SP_UNLIKELY(!s)) sp_nil_recv("<<"); if (!t)return;if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}sp_fd_append_len(s,t,(int64_t)strlen(t));}
/* Binary-safe append: sizes the operand with the header length so an embedded
   NUL is preserved (Ruby String#<< / concat on a marked spinel string). */
/* Replace the buffer contents in place (the handle stays stable, so every
   alias and container holding it observes the new value; #3227). A US-ASCII
   name's copy that takes bytes above ASCII is a UTF-8 String. */
static inline void sp_String_set_encoded(sp_String*s,const char*t,int binary){
  if(!s||!t)return;
  if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}
  size_t tl=sp_str_byte_len(t);
  int a7=(tl==0)||sp_str_is_ascii7(t);
  int valid_nonascii = !a7 && sp_str_valid_nonascii(t);
  if(SP_UNLIKELY(s->ascii_name)&&!a7&&!sp_str_ascii_name(t)&&!sp_bytes_all_ascii7_small(t,tl))s->ascii_name=0;
  int unchecked = sp_str_coderange_unknown(t);
  s->len=0;
  /* Publish bytes and encoding together, then restore the source coderange. */
  sp_fd_append_encoded(s,t,(int64_t)tl,binary);
  SP_ATOMIC_STORE(&s->coderange_unknown, unchecked, __ATOMIC_RELAXED);
  if(a7)sp_fd_mark_ascii7(s);
  else sp_str_set_valid_nonascii(s, valid_nonascii);
}
static inline void sp_String_set_bin(sp_String*s,const char*t){
  sp_String_set_encoded(s,t,-1);
}
/* A read into an output buffer leaves the buffer in ASCII-8BIT. */
static inline void sp_String_set_read_bytes(sp_String*s,const char*t){
  sp_String_set_encoded(s,t,1);
}
/* A splice takes the encoding selected by the compatibility rule. */
static inline void sp_String_set_bin_enc(sp_String*s,const char*t){
  if(!s||!t)return;
  int tbin=sp_str_is_binary(t);
  int tasc=sp_str_ascii_name(t);
  sp_String_set_encoded(s,t,(tbin||s->binary)?tbin:-1);
  if(tasc)s->ascii_name=1;
}
/* String#replace takes the argument's US-ASCII name too, or drops the receiver's */
static inline void sp_String_replace_enc(sp_String*s,const char*t){
  if(!s||!t)return;
  int tasc=sp_str_ascii_name(t);
  sp_String_set_bin_enc(s,t);
  if(!s->binary)s->ascii_name=tasc;
}
/* The encoding `s << t` leaves s in, read before t's tl bytes go in, as
   CRuby's compatibility rule picks it (sp_str_cat_binary): an ASCII-only
   operand keeps the receiver's, an ASCII-only receiver takes the operand's
   -- `+"hdr" << png.b` is ASCII-8BIT -- and two runs with high bytes in
   different encodings cannot be joined: Encoding::CompatibilityError, raised
   before s changes. US-ASCII names also take the operand encoding
   when the first non-ASCII byte arrives. */
void sp_str_enc_incompatible(int recv_bin);
/* -1 preserves the receiver's encoding, otherwise take t's binary tag. */
static inline int sp_String_append_enc_as(sp_String*s,const char*t,size_t tl,int tb){
  if(SP_EXPECT((int)s->binary==tb&&!s->ascii_name,1))return -1;
  for(size_t i=0;i<tl;i++)
    if((unsigned char)t[i]>=0x80){
      if(s->len>0&&!sp_fd_is_ascii7(s)&&!sp_str_ascii_only(s->data))sp_str_enc_incompatible((int)s->binary);
      return tb;
    }
  return -1;
}
/* A span has only bytes. A whole String also has a coderange, which a
   byte-table translation can leave different from what its bytes imply. */
sp_bool sp_str_valid_encoding(const char *s);
enum { SP_JOIN_UNKNOWN, SP_JOIN_ASCII, SP_JOIN_VALID, SP_JOIN_UNSCANNED };
static inline int sp_str_join_start(const char *s, int ascii) {
  return ascii ? SP_JOIN_ASCII : sp_str_valid_nonascii(s) ? SP_JOIN_VALID : SP_JOIN_UNSCANNED;
}
static inline int sp_str_join_next(int range, const char *s, const char *t, int ascii, int more) {
  /* An ordinary final operand can leave the result for a later byte scan.
     With more operands, validate the prefix once: a later translation
     may carry a coderange that cannot be recovered from the bytes. */
  if (range == SP_JOIN_UNSCANNED) {
    if (ascii && sp_bytes_all_ascii7_small(t, sp_str_byte_len(t))) return range;
    if (!more && !ascii && !sp_str_valid_nonascii(t)) return SP_JOIN_UNKNOWN;
    if (sp_str_coderange_unknown(s) || !sp_str_valid_encoding(s)) return SP_JOIN_UNKNOWN;
    range = sp_str_ascii_only(s) ? SP_JOIN_ASCII : SP_JOIN_VALID;
  }
  if (ascii || range == SP_JOIN_UNKNOWN) return range;
  if (sp_str_valid_nonascii(t)) return SP_JOIN_VALID;
  if (sp_str_ascii_only(t)) return range;
  return sp_str_valid_encoding(t) ? SP_JOIN_VALID : SP_JOIN_UNKNOWN;
}
static inline void sp_fd_join_finish(sp_String *s, int range) {
  if (range == SP_JOIN_ASCII) sp_fd_mark_ascii7(s);
  else if (range == SP_JOIN_VALID) sp_str_set_valid_nonascii(s, 1);
}
/* A gsub tail points inside the subject. Read the encoding from the
   subject and check the bytes of the span itself for ASCII. */
static inline void sp_String_append_span(sp_String*s,const char*subject,const char*t,size_t tl){
  if (SP_UNLIKELY(!s)) sp_nil_recv("<<"); if (!t)return;
  if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}
  if(tl==0){sp_fd_sync_binary(s);return;}
  int recv_a7=(s->len==0)||sp_fd_is_ascii7(s);
  int keep_a7=recv_a7&&tl<=64&&sp_bytes_all_ascii7_small(t,tl);
  int enc=keep_a7?-1:sp_String_append_enc_as(s,t,tl,sp_str_is_binary(subject));
  sp_fd_append_encoded(s,t,(int64_t)tl,enc);
  if(keep_a7)sp_fd_mark_ascii7(s);
}
static inline void sp_String_append_n(sp_String*s,const char*t,size_t tl){
  sp_String_append_span(s,t,t,tl);
}
static inline void sp_fd_append_known(sp_String*s,const char*t,size_t tl,int t_a7){
  int range = sp_str_join_start(s->data, !s->len || sp_fd_is_ascii7(s));
  int enc = -1;
  if (!t_a7) {
    int tb = sp_str_is_binary(t);
    if ((tb != (int)s->binary || s->ascii_name) && !sp_str_ascii_only(t)) {
      if (s->len && !sp_str_ascii_only(s->data)) sp_str_enc_incompatible((int)s->binary);
      enc = tb;
      range = SP_JOIN_ASCII;
    }
  }
  range = sp_str_join_next(range, s->data, t, t_a7, 0);
  if(SP_EXPECT(t_a7&&tl<(size_t)(s->cap-s->len),1)){
    /* An ASCII append that fits preserves the encoding. t may alias s. */
    memmove(s->data+s->len,t,tl);
    s->len+=(int64_t)tl;
    s->data[s->len]=0;
    sp_fd_publish(s);
  }else{
    sp_fd_append_encoded(s,t,(int64_t)tl,enc);
  }
  sp_fd_join_finish(s, range);
}
static inline void sp_String_append_bin(sp_String*s,const char*t){
  if (SP_UNLIKELY(!s)) sp_nil_recv("<<"); if (!t)return;
  if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}
  size_t tl=sp_str_byte_len(t);
  if(tl==0){sp_fd_sync_binary(s);return;}
  int t_a7=sp_str_is_ascii7(t);
  sp_fd_append_known(s,t,tl,t_a7);
}
/* sp_String_append_bin of a frozen literal (fzl_emit_defs): its byte length
   and 7-bit bit, which its const header holds, are the compiler's constants */
static inline void sp_String_append_lit(sp_String*s,const char*t,size_t tl,int t_a7){
  if (SP_UNLIKELY(!s)) sp_nil_recv("<<");
  if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}
  if(tl==0){sp_fd_sync_binary(s);return;}
  sp_fd_append_known(s,t,tl,t_a7);
}
/* concat(a, b, ...) with the arguments already taken (CRuby's
   rb_str_concat_multi: every argument is a value before the first change, so
   `s.concat(s, s)` appends the String as it was, and an argument an earlier
   one's evaluation changed is read as it is now). The arguments are the
   handles of the Strings, read here and not before; the receiver's own bytes
   are kept aside once, only when the receiver is among them. The appends
   cannot collect, so the handles need no root here. The encodings are
   checked over every argument first, as CRuby does: one that cannot join
   raises Encoding::CompatibilityError with the receiver unchanged (and
   before the receiver's bytes are kept aside). Only an argument with high
   bytes in the other encoding reads the receiver's bytes, so building an
   ASCII or same-encoding String with concat stays linear. */
static inline void sp_String_concat_multi(sp_String *s, int n, sp_String *const *a) {
  if (SP_UNLIKELY(!s)) sp_nil_recv("concat");
  if (sp_String_is_immutable(s)) { sp_raise_frozen_str(s->data); return; }
  int64_t orig_len = s->len;
  int orig_a7 = (orig_len == 0) || sp_fd_is_ascii7(s);
  int range = sp_str_join_start(s->data, orig_a7);
  int bin = (int)s->binary, high = 0;   /* high: an argument before brought high bytes */
  int has_self = 0;
  size_t total_len = 0;
  for (int i = 0; i < n; i++) {
    sp_String *ai = a[i];
    if (!ai) continue;
    int64_t al = ai->len;
    if (al > 0) {
      if ((size_t)al > SIZE_MAX - total_len) sp_oom_die();
      total_len += (size_t)al;
      if (ai == s) has_self = 1;
    }
    int ai_a7 = (al == 0) || sp_str_is_ascii7(ai->data);
    range = sp_str_join_next(range, s->data, ai->data, ai_a7, i + 1 < n);
    int tb = sp_str_is_binary(ai->data);
    if (tb == bin) {
      if (!high && ai != s && !ai_a7) high = !sp_str_ascii_only(ai->data);
      continue;
    }
    if (ai_a7 || sp_str_ascii_only(ai->data)) continue;
    if (high || (!orig_a7 && !sp_str_ascii_only(s->data))) sp_str_enc_incompatible(bin);
    bin = tb; high = 1;
  }
  if (total_len == 0) { sp_fd_sync_binary(s); return; }
  uint64_t new_len = (uint64_t)orig_len + (uint64_t)total_len;
  if (new_len < (uint64_t)orig_len || new_len > (uint64_t)(INT64_MAX / 2 - 16) ||
      new_len > (uint64_t)(SIZE_MAX / 2 - SP_FD_OVH - 16)) sp_oom_die();
  char self_stack[512];
  char *self_copy = NULL;
  if (has_self) {
    if ((size_t)orig_len <= sizeof(self_stack)) {
      self_copy = self_stack;
    } else {
      self_copy = (char *)malloc((size_t)orig_len);
      if (!self_copy) sp_oom_die();
    }
    memcpy(self_copy, s->data, (size_t)orig_len);
  }
  if (!sp_fd_grow(s, (int64_t)new_len)) {
    if (self_copy && self_copy != self_stack) free(self_copy);
    return;
  }
  char *dst = s->data + orig_len;
  for (int i = 0; i < n; i++) {
    sp_String *ai = a[i];
    if (!ai) continue;
    size_t al = (size_t)(ai == s ? orig_len : ai->len);
    if (al == 0) continue;
    memcpy(dst, ai == s ? self_copy : ai->data, al);
    dst += al;
  }
  if (self_copy && self_copy != self_stack) free(self_copy);
  s->len = (int64_t)new_len;
  s->data[s->len] = 0;
  if (high) s->ascii_name = 0;
  if (bin != (int)s->binary) {
    s->binary = (unsigned)bin;
    if (!bin) sp_str_as_text(s->data);
  }
  sp_fd_publish(s);
  sp_fd_join_finish(s, range);
}
/* Handle wrap for CODEGEN-emitted sources only: every spinel-emitted string
   carries a marker byte at s[-1], so the frozen state (0xf1: an explicit
   .freeze / frozen_string_literal) can be inherited safely. Runtime-internal
   callers pass bare C literals with NO marker -- they must use the plain
   sp_String_new above (reading s[-1] there is OOB and, under clang's rodata
   layout, misreads as frozen; cf. the #282 marker-probe lesson). */
/* The frozen spelling for Symbol#name and internal byte readers. */
const char*sp_sym_to_s_frozen(sp_sym id);
/* The handle a literal or a live payload already has is found inline,
   and only a String that needs a new handle calls the constructor below:
   its frame (six saved registers and the stack guard) cost a literal's
   store about 45 instructions (`@e = "c"` in a by-value object's
   initialize, bm_object_new_init). */
/* A slot takes such a String: its handle becomes the String, over the bytes
   where they are (the length and the binary tag from the header, a frozen
   mark into the handle's), and the bytes become its payload (0xfd). No
   allocation and no copy: what wrapping a builtin's answer cost. */
static inline sp_String*sp_String_adopt(const char*s,sp_String*o){
  sp_str_hdr*h=((sp_str_hdr*)(s-1))-1;
  unsigned char mk=((const unsigned char*)s)[-1];
  o->len=(int64_t)sp_str_byte_len(s);
  o->binary=(h->size&SP_STR_SIZE_BINARY)!=0;
  if(mk!=SP_STR_MARKER_HEAP)sp_String_freeze(o);
  if(o->len==0)h->size|=SP_STR_SIZE_ASCII7;
#ifdef SP_THREADS
  SP_ATOMIC_FENCE(__ATOMIC_RELEASE);
#endif
  ((unsigned char*)s)[-1]=SP_STR_MARKER_PAYLOAD;
  return o;
}
/* A static of one byte or none (0xff: the character table s[i] answers
   from, and the empty String) has no header, mark or literal object to ask:
   its handle is laid out directly, as sp_String_new_inline_len would lay it
   out. Taking a character into a local made one through the general
   constructor, about 200 instructions of the 300 bm_json_parse spent per
   character over the default build. */
SP_NOINLINE sp_String *sp_String_new_static1(unsigned char c);
SP_NOINLINE sp_String *sp_String_new_shared_make(const char *s);
static inline sp_String*sp_String_new_shared(const char*s){
  if(!s)return NULL;
  unsigned char mk=((const unsigned char*)s)[-1];
  if(mk==SP_STR_MARKER_PAYLOAD){sp_String*o=(sp_String*)(void*)((sp_str_hdr*)sp_fd_base(s))->next;if(o)return o;}
  if(mk==SP_STR_MARKER_HEAP||mk==SP_STR_MARKER_HEAP_FROZEN){sp_String*o=sp_str_born_owner(s);if(o)return sp_String_adopt(s,o);}
  if(mk==SP_STR_MARKER_STATIC&&(!s[0]||!s[1]))return sp_String_new_static1((unsigned char)s[0]);
  if(mk==SP_STR_MARKER_FROZEN){sp_String*lh=sp_String_of_literal(s);if(lh)return lh;
    /* (a heap String .freeze made 0xf1 is no literal: its handle, when it
       was born in one) */
    sp_String*o=sp_str_born_owner(s);if(o)return sp_String_adopt(s,o);
  }
  return sp_String_new_shared_make(s);
}
/* The handle a Hash key stands for (sp_String_key_handle): a frozen handle's payload, which
   sp_hash_key_str keeps as the key, answers that handle through the owner
   link; any other key (a frozen copy, a static) a new frozen handle over it. */
static inline sp_String*sp_String_key_handle(const char*k){
  if(!k)return NULL;
  if(((const unsigned char*)k)[-1]==SP_STR_MARKER_PAYLOAD){sp_String*o=(sp_String*)(void*)((sp_str_hdr*)sp_fd_base(k))->next;if(o)return o;}
  return sp_String_new_shared(k);
}
/* A Hash#slice argument that may be stored as itself: frozen, and for a
   0xfd payload still its owner's current payload. A payload a concurrent
   replace has since swapped out reads frozen through its owner (and
   retires to 0xf9), but its bytes are the pre-replace snapshot while its
   handle answers the new bytes, so storing it would key the entry by
   bytes a lookup by that handle cannot find. */
static inline sp_bool sp_str_slice_arg_frozen(const char*k){
  if(!k||!sp_str_is_frozen_val(k))return FALSE;
  unsigned char mk=sp_str_marker_load(k);
  if(mk==SP_STR_MARKER_RETIRED)return FALSE;
  if(mk==SP_STR_MARKER_PAYLOAD){sp_String*o=(sp_String*)(void*)((sp_str_hdr*)sp_fd_base(k))->next;if(!o||o->data!=k)return FALSE;}
  return TRUE;
}
/* A mutable copy for dup and unary plus. Read all source marks before allocation. */
static inline sp_String*sp_String_new_unfrozen(const char*s){
  if(!s)return NULL;
  int bin=sp_str_is_binary(s);
  int64_t len=(int64_t)sp_str_byte_len(s);
  int a7=(len==0)||sp_str_is_ascii7(s);
  int ascii_name=sp_str_ascii_name(s);
  int valid_nonascii=sp_str_valid_nonascii(s);
  int unchecked=sp_str_coderange_unknown(s);
  sp_String*r=sp_String_new_inline_len(s,len);
  r->coderange_unknown=unchecked;
  r->ascii_name=ascii_name;
  if(bin){r->binary=1;sp_fd_publish(r);}
  if(a7)sp_fd_mark_ascii7(r);
  else r->valid_nonascii=valid_nonascii;
  return r;
}
/* sp_String_new_shared for a String no one else holds (a literal's copy, a
   temporary, a plain String a handle parameter reads off the boxed channel):
   the same length and marks, over a payload inside the object. */
static inline sp_String*sp_String_new_fresh(const char*s){
  if(!s)return NULL;
  if(((const unsigned char*)s)[-1]==SP_STR_MARKER_PAYLOAD){sp_String*o=(sp_String*)(void*)((sp_str_hdr*)sp_fd_base(s))->next;if(o)return o;}
  /* one representation: a heap byte string a builtin answered is a temporary
     no other name holds; the handle adopts its bytes (sp_String_new_shared) */
  if(((const unsigned char*)s)[-1]==SP_STR_MARKER_HEAP)return sp_String_new_shared(s);
  int frozen=sp_str_is_frozen_val(s);
  /* (one representation: a literal's bytes are the literal's own handle) */
  sp_String *lh = sp_String_of_literal(s);
  if (lh) return lh;
  sp_String *r = sp_String_new_unfrozen(s);
  if(frozen){sp_gc_hdr*h=(sp_gc_hdr*)((char*)r-sizeof(sp_gc_hdr));h->frozen=1;}
  return r;
}
/* force_encoding / encode! on a handle: the ASCII-8BIT tag goes on the
   handle, where every later growth re-stamps it from (sp_fd_publish), and
   into the bytes now. The two text modes differ for interning.
   A negative mode leaves the tags alone. A frozen String refuses
   either way, as CRuby does (#3334). */
enum { SP_STR_UTF8 = 0, SP_STR_BINARY = 1, SP_STR_US_ASCII = 2 };
static inline int sp_str_encoding_mode_of(const char *s) {
  return sp_str_is_binary(s) ? SP_STR_BINARY : sp_str_ascii_name(s) ? SP_STR_US_ASCII : SP_STR_UTF8;
}
static inline void sp_str_retag(sp_String *s, int mode, int previous, int ascii) {
  if (previous != mode) {
    sp_str_set_valid_nonascii(s, 0);
    SP_ATOMIC_STORE(&s->coderange_unknown, mode != SP_STR_US_ASCII && !ascii, __ATOMIC_RELAXED);
  }
  s->ascii_name = mode == SP_STR_US_ASCII;
}
/* Start a substitution in the subject's encoding, before the first append. */
static inline sp_String *sp_String_new_empty_like(const char *s) {
  SP_GC_ROOT_STR(s);
  sp_String *out = sp_String_new("");
  out->binary = sp_str_is_binary(s);
  out->ascii_name = sp_str_ascii_name(s);
  sp_fd_sync_binary(out);
  return out;
}
static inline sp_String*sp_String_force_encoding(sp_String*s,int mode){
  if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return s;}
  if(mode<0)return s;
  int a7=(s->len==0)||sp_fd_is_ascii7(s);
  sp_str_retag(s, mode, sp_str_encoding_mode_of(s->data), a7);
  s->binary=mode==SP_STR_BINARY;
  sp_str_hdr*h=(sp_str_hdr*)sp_fd_base(s->data);
  if(s->binary)sp_str_hdr_size_or(h,SP_STR_SIZE_BINARY);else sp_str_hdr_size_and(h,~SP_STR_SIZE_BINARY);
  sp_str_hash_word_store(h,0);  /* the BINARY tag feeds the hash of a non-ASCII String; no generation bump: CRuby's gsub does not raise for a force_encoding in its block */
  sp_str_lcache_drop_only(s->data);
  if(a7)sp_fd_mark_ascii7(s);
  return s;
}
/* A mutable byte result can be retagged before a slot adopts its
   handle. Apply the same destination to both forms. */
static inline const char *sp_str_apply_encoding(const char *s, int mode) {
  if (!s || mode < 0) return s;
  sp_String *owner = sp_str_fd_owner(s);
  if (owner) {
    sp_String_force_encoding(owner, mode);
    return s;
  }
  if (sp_str_marker_load(s) == SP_STR_MARKER_HEAP) {
    owner = sp_str_born_owner(s);
    if (owner) sp_str_retag(owner, mode, sp_str_encoding_mode_of(s), !sp_str_byte_len(s) || sp_str_is_ascii7(s));
  }
  return mode == SP_STR_BINARY ? sp_str_as_binary(s) : sp_str_as_text(s);
}
/* (an empty join is never BINARY: a String of that name keeps it when UTF-8 text goes in) */
static inline const char *sp_join_result(const char *r, size_t len, int mode) {
  return sp_str_apply_encoding(r, len || mode != SP_STR_BINARY ? mode : SP_STR_UTF8);
}
static inline const char*sp_String_cstr(sp_String*s){return s->data;}
/* Borrow the current bytes of a nullable handle (NULL for nil). */
static inline const char*sp_String_cstr_nil(sp_String*s){return s?s->data:NULL;}
static inline int64_t sp_String_length(sp_String*s){return s->len;}

/* Borrow the handle in a checked String result when the caller reads bytes. */
static inline sp_String *sp_obj_to_str_handle(int cls_id, void *object) {
  int found;
  sp_RbVal value = sp_obj_to_str_fn(cls_id, object, &found);
  return value.tag == SP_TAG_NIL ? NULL : (sp_String *)value.v.p;
}

/* Box a managed String, using the owner of its live payload or the
   static handle of a frozen literal when it already has one. */
static inline sp_RbVal sp_box_str_new(const char *v) {
  return sp_box_nullable_obj(sp_String_new_shared(v), SP_BUILTIN_STRBUF);
}

/* sp_box_str_new for a String that may be nil (NULL): the nil box, else the new String's handle box */
static inline sp_RbVal sp_box_nullable_str_new(const char *v) { return v ? sp_box_str_new(v) : sp_box_nil(); }

/* A new String a call answers in bytes it may share with others (Integer#chr
   answers a one-character table's), boxed for something that keeps the box:
   a new handle over a copy of them, which an append through any copy of the
   box changes. */
static inline sp_RbVal sp_box_str_fresh(const char *v) {
  return v ? sp_box_obj(sp_String_new_fresh(v), SP_BUILTIN_STRBUF) : sp_box_nil();
}

/* encode! on a handle, given the String encode answered for it (lib/sp_cold.c) */
void sp_String_encode_into(sp_String *h, const char *t);
/* Cold in-place mutators (compiled once in lib/sp_string.c). */
void sp_String_prepend(sp_String*s,const char*t);
void sp_String_insert(sp_String*s,int64_t idx,const char*t);
void sp_String_splice_chars(sp_String *s, sp_int from, sp_int n, const char *val, int single_byte, int keep_enc);
void sp_String_splice_bytes(sp_String *s, sp_int start, sp_int len, const char *val, sp_int vstart, sp_int vlen, int keep_enc);
void sp_String_splice_match(sp_String *s, sp_int start, sp_int len, const char *val);
void sp_String_replace(sp_String*s,const char*t);
sp_String*sp_String_dup(sp_String*s);
/* String#-@ and #dedup's table of frozen Strings, one per generated unit
   (spinel_rt.h owns it and marks it from its roots), compiled once in
   lib/sp_string.c. lits points at the unit's frozen literals, which the
   first request enters and clears. The heap lock guards the table. */
typedef struct { const char **tab; size_t cap, len, marked; } sp_fstr_table;   /* marked: len at the last collection */
/* The frozen String of s's bytes and encoding, a frozen copy of s entered
   when there is none. */
const char *sp_fstr_dedup(sp_fstr_table *t, const char *const **lits, const char *s, int ascii_name);
/* The entry of f's bytes and encoding, f itself entered when there is none. */
const char *sp_fstr_intern(sp_fstr_table *t, const char *const **lits, const char *f);
/* The entry of s's bytes and encoding, or NULL; enters nothing but the
   unit's frozen literals. */
const char *sp_fstr_find(sp_fstr_table *t, const char *const **lits, const char *s);
void sp_fstr_mark(sp_fstr_table *t);
/* Typed Symbol#name's cache of one frozen String per Symbol, one per
   generated unit as its Symbol ids are (spinel_rt.h owns and marks it),
   filled here through the unit's frozen-string table. */
typedef struct { sp_String **tab; sp_int cap; int added; } sp_sym_name_cache;   /* added: since the last collection */
sp_String *sp_sym_name_handle_in(sp_sym_name_cache *c, sp_fstr_table *t, const char *const **lits, sp_sym id);
/* NoMethodError#name of the Symbol id, in a unit whose first nstatic ids
   are its static Symbols: the Symbol, or for one interned at run time the
   frozen String Symbol#name answers */
sp_RbVal sp_sym_missing_name_in(sp_sym_name_cache *c, sp_fstr_table *t, const char *const **lits,
                                sp_int id, sp_int nstatic);
void sp_sym_name_cache_mark(sp_sym_name_cache *c);
#endif /* SP_STRING_H */
