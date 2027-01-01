/* sp_string.c -- the cold sp_String in-place mutators (see sp_string.h).
   prepend / insert / replace / dup are off the hot string-building path, so they
   are compiled once here instead of inline in every generated TU. */
#include "sp_string.h"
#include "sp_str.h"   /* sp_str_dup (sp_str_keep_copy) */
#include <string.h>

void sp_String_prepend(sp_String*s,const char*t){SP_GC_ROOT(s);SP_GC_ROOT_STR(t);if (SP_UNLIKELY(!s)) sp_nil_recv("prepend"); if (!t)return;if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}int64_t tl=(int64_t)strlen(t);if(!sp_fd_grow(s,s->len+tl))return;memmove(s->data+tl,s->data,s->len+1);memcpy(s->data,t,tl);s->len+=tl;sp_fd_publish(s);}
/* String#insert(idx, str): insert at idx; negative idx is relative to len+1. */
void sp_String_insert(sp_String*s,int64_t idx,const char*t){SP_GC_ROOT(s);SP_GC_ROOT_STR(t);if (SP_UNLIKELY(!s)) sp_nil_recv("insert"); if (!t)return;if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}int64_t tl=(int64_t)strlen(t);if(tl==0)return;if(idx<0)idx+=s->len+1;if(idx<0)idx=0;if(idx>s->len)idx=s->len;if(!sp_fd_grow(s,s->len+tl))return;memmove(s->data+idx+tl,s->data+idx,s->len-idx+1);memcpy(s->data+idx,t,tl);s->len+=tl;sp_fd_publish(s);}
/* Whether the n bytes at p are all below 0x80. */
static int sp_bytes_ascii(const char *p, size_t n) {
  for (size_t i = 0; i < n; i++) if ((unsigned char)p[i] >= 0x80) return 0;
  return 1;
}
/* The in-place splice: bytes [b, e) of s replaced by the vl bytes at v,
   where s lives. The tail moves and nothing else is copied; a splice into a
   new String written back (sp_String_set_bin) copied the whole receiver
   twice, so a loop of splices was quadratic in its length. `bin` is the
   encoding the result takes: 1 BINARY, 0 text, -1 the receiver's own. The
   caller has made every check but this one: FrozenError, after them, where
   sp_String_set_bin raised it after the splice it was handed. v may be a
   view of s's own bytes (`s[0] = s`), and is copied first.

   SP_STR_SIZE_ASCII7 records that every byte is ASCII. A splice preserves
   that proof only when the replacement and affected bytes are ASCII. An
   arbitrary splice leaves the next reader to check the resulting bytes. */
static void sp_String_splice_in(sp_String *s, size_t b, size_t e, const char *v, size_t vl, int bin, int v_usascii) {
  if (sp_String_is_immutable(s)) { sp_raise_frozen_str(s->data); return; }
  char *own = NULL;
  if ((uintptr_t)v >= (uintptr_t)s->data && (uintptr_t)v <= (uintptr_t)(s->data + s->len)) {
    own = (char *)malloc(vl + 1);
    if (!own) sp_oom_die();
    memcpy(own, v, vl);
    v = own;
  }
  size_t bl = (size_t)s->len, nl = bl - (e - b) + vl;
  const unsigned char *o = (const unsigned char *)s->data;
  int ascii7 = nl == 0 ||
               (sp_str_is_ascii7(s->data) && sp_bytes_ascii(v, vl) && sp_bytes_ascii(s->data + b, e - b) &&
                (b == 0 || o[b - 1] < 0x80) && (e == bl || o[e] < 0x80));
  /* a US-ASCII String of ASCII that takes bytes above it is no longer one */
  int retag = s->ascii_name && !v_usascii && !sp_bytes_ascii(v, vl) && sp_bytes_ascii(s->data, b) && sp_bytes_ascii(s->data + e, bl - e);
  if (!sp_fd_grow(s, (int64_t)nl)) { free(own); return; }
  char *d = s->data;
  memmove(d + b + vl, d + e, bl - e);
  memcpy(d + b, v, vl);
  s->len = (int64_t)nl; d[nl] = 0;
  free(own);
  if (retag) s->ascii_name = 0;
  if (bin == 1) s->binary = 1;
  else if (bin == 0 && s->binary) { s->binary = 0; sp_str_as_text(d); }
  sp_fd_publish(s);
  if (ascii7) sp_str_mark_ascii7(d);
}
/* s[from, n] = val by characters, in place: String#[]= of an index, a start
   and a length, a Range or a substring, and String#insert. It checks the
   length and start before splicing. A String store can use byte indexing
   chosen before the replacement's conversion changes the receiver.
   The result's encoding is the one its pieces joined in: the receiver's, unless
   val has high bytes in the other encoding, which the result takes where
   the receiver's kept bytes are all ASCII and is BINARY where they are not.
   keep_enc leaves the receiver's encoding as it is, as sp_String_set_bin did.

   Neither splice roots s or val: nothing in them allocates from the
   collector before the bytes are written (growth and a moved payload's
   retirement are malloc and realloc), so neither can be collected under
   them, and a raise from a check leaves no root of theirs behind (an inline
   rescue does not restore sp_gc_nroots). */
void sp_String_splice_chars(sp_String *s, sp_int from, sp_int n, const char *val, int single_byte, int keep_enc) {
  if (SP_UNLIKELY(!s)) sp_nil_recv("[]=");
  /* (an empty String with the marker byte the readers look behind: a bare
     "" has none, and sp_str_byte_len reads the byte before it) */
  if (!val) val = sp_str_empty;
  const char *d = s->data;
  if (n < 0) { sp_raise_cls("IndexError", sp_sprintf("negative length %lld", (long long)n)); return; }
  int bin = keep_enc ? -1 : sp_str_splice_encoding(d, val);
  sp_int len = (sp_int)sp_str_length(d);
  sp_int from0 = from;
  if (from < 0) from += len;
  if (from < 0 || from > len) {
    sp_raise_cls("IndexError", sp_sprintf("index %lld out of string", (long long)from0));
    return;
  }
  if (n > len - from) n = len - from;
  size_t bl = sp_str_byte_len(d), b, e, fb;
  if (single_byte || sp_str_fixed_width(d, &fb) || sp_str_is_binary(d)) { b = (size_t)from; e = b + (size_t)n; }
  else {
    b = sp_utf8_byte_offset(d, from);
    e = b;
    for (sp_int k = n; k > 0 && e < bl; k--) e += sp_utf8_unit_len(d + e, bl - e);
    if (e > bl) e = bl;
  }
  sp_String_splice_in(s, b, e, val, sp_str_byte_len(val), bin, sp_str_ascii_name(val));
}
/* String#bytesplice(start, len, val, vstart, vlen) in place: bytes
   start...start+len of s replaced by bytes vstart...vstart+vlen of val,
   checked as sp_str_bytesplice5 checks them (sp_str_bytesplice_check), and
   the result in the encoding the two are compatible in, or with keep_enc the
   receiver's own. */
void sp_String_splice_bytes(sp_String *s, sp_int start, sp_int len, const char *val, sp_int vstart, sp_int vlen, int keep_enc) {
  if (SP_UNLIKELY(!s)) sp_nil_recv("bytesplice");
  if (!val) val = &("\xff" "")[1];
  int bin = sp_str_bytesplice_check(s->data, &start, &len, val, &vstart, &vlen);
  sp_String_splice_in(s, (size_t)start, (size_t)(start + len), val + vstart, (size_t)vlen, keep_enc ? -1 : bin,
                      sp_str_ascii_name(val));
}
/* A match supplies a byte span in the pre-conversion String. The replacement
   may have changed the String, including the character boundaries at that span. */
void sp_String_splice_match(sp_String *s, sp_int start, sp_int len, const char *val) {
  if (!s) sp_nil_recv("[]=");
  const char *bytes = sp_String_cstr(s);
  if (!val) val = sp_str_empty;
  int bin = sp_str_splice_encoding(bytes, val);
  if (sp_String_is_immutable(s)) sp_raise_frozen_str(bytes);
  size_t begin = (size_t)start, count = (size_t)len, length = (size_t)s->len;
  if (begin > length || (begin == length && count > 0)) return;
  size_t replacement = sp_str_byte_len(val);
  if (count > length - begin) {
    if (replacement == count) replacement = length - begin;
    count = length - begin;
  }
  sp_String_splice_in(s, begin, begin + count, val, replacement, bin, sp_str_ascii_name(val));
}
/* String#replace(s): replace entire content. */
void sp_String_replace(sp_String*s,const char*t){SP_GC_ROOT(s);SP_GC_ROOT_STR(t);if (SP_UNLIKELY(!s)) sp_nil_recv("replace"); if (!t)return;if(sp_String_is_immutable(s)){sp_raise_frozen_str(s->data);return;}int64_t tl=(int64_t)strlen(t);if(!sp_fd_grow(s,tl))return;memcpy(s->data,t,tl);s->data[tl]='\0';s->len=tl;sp_fd_publish(s);}
sp_String*sp_String_dup(sp_String*s){SP_GC_ROOT(s);return sp_String_new(s->data);}
/* The first growth past an inline payload (sp_String_new_inline_len) moves
   it to a malloc'd block, which the object now owns: its bytes are counted
   and the finalizer that frees them installed, as sp_String_new_len does
   from the start. The inline room stays part of the object. Rare, and kept
   out of sp_fd_grow so that one still inlines into every append. */
int sp_fd_grow_inline(sp_String *s, int64_t need){
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)s - sizeof(sp_gc_hdr));
  int64_t new_cap = sp_fd_grow_cap(s, need);
  sp_str_lcache_drop(s->data);
  char *raw = sp_fd_alloc(SP_FD_OVH + new_cap);
  if (!raw) return 0;
  char *data = sp_fd_setup(raw);
  /* the whole old room, as the realloc of an outside payload keeps it: a
     caller may have set len short of bytes it still reads (set_bin of the
     String's own bytes empties it, then appends them) */
  memcpy(data, s->data, (size_t)(s->cap > s->len ? s->cap : s->len) + 1);
  s->cap = new_cap; s->data = data; sp_fd_own(s);
  h->size += s->cap + SP_FD_OVH; sp_gc_bytes_add(s->cap + SP_FD_OVH);
  if (!h->finalize) { h->finalize = sp_String_fin; sp_slab_set_fin(h); }
  return 1;
}

/* sp_fd_grow of a payload outside its handle (lib/sp_string.h). */
int sp_fd_grow_outside(sp_String *s, int64_t need){
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)s - sizeof(sp_gc_hdr));
  int64_t new_cap = sp_fd_grow_cap(s, need);
  sp_str_lcache_drop_only(s->data);
  char *old = sp_fd_base(s->data);
  char *raw = sp_fd_alloc(SP_FD_OVH + new_cap);
  if (!raw) return 0;
  char *data = sp_fd_setup(raw);
  /* the whole old room, as sp_fd_grow_inline copies it */
  memcpy(data, s->data, (size_t)s->cap + 1);
  /* (the header and the live count move by the difference, as
     sp_gc_payload_resize moves them: the old room was counted when it was
     made, and the retired block is in no object's size from here) */
  int64_t old_cap = s->cap;
  s->cap = new_cap; s->data = data; sp_fd_own(s);
  h->size += new_cap - old_cap; sp_gc_bytes_add((size_t)(new_cap - old_cap));
  sp_fd_retire(old, (size_t)old_cap + SP_FD_OVH);
  return 1;
}

/* The cached spelling for Symbol#name and internal byte readers. The symbol
   table's name has no frozen header of its own, so every symbol has one
   frozen copy (0xf1, sp_sym_str_tag), built on first use and retained as long
   as the symbol. Its header holds the length, hash and encoding flags. The
   public to_s and id2name operations allocate their own String handles. */
typedef struct { sp_str_hdr h; unsigned char m; char d[]; } sp_sym_str_obj;
static const char**sp_sym_str_tab=NULL;
static sp_int sp_sym_str_cap=0;
const char*sp_sym_to_s_frozen(sp_sym id){
  const char*nm=sp_sym_name_fn?sp_sym_name_fn(id):sp_str_empty;
  if(id<0||!sp_sym_name_fn)return nm;
  SP_HEAP_LOCK();
  const char*hit=id<sp_sym_str_cap?sp_sym_str_tab[id]:NULL;
  SP_HEAP_UNLOCK();
  if(hit)return hit;
  size_t n=sp_str_byte_len(nm);
  sp_sym_str_obj*o=(sp_sym_str_obj*)malloc(sizeof(sp_sym_str_obj)+n+1);
  if(!o)return nm;
  int ascii7=1;
  for(size_t i=0;i<n;i++)if((unsigned char)nm[i]>=0x80)ascii7=0;
  o->h.next=(sp_str_hdr*)&sp_sym_str_tag;
  o->h.size=(uint32_t)(n+1)|(ascii7?SP_STR_SIZE_ASCII7:0u)|(sp_str_is_binary(nm)?SP_STR_SIZE_BINARY:0u);
  o->h.len=(uint32_t)n;o->h.hash=0;
  o->m=SP_STR_MARKER_FROZEN;memcpy(o->d,nm,n);o->d[n]=0;
  SP_HEAP_LOCK();
  if(id>=sp_sym_str_cap){
    sp_int nc=sp_sym_str_cap?sp_sym_str_cap:64;
    while(nc<=id)nc*=2;
    const char**nt=(const char**)realloc((void*)sp_sym_str_tab,(size_t)nc*sizeof(const char*));
    if(nt){
      memset((void*)(nt+sp_sym_str_cap),0,(size_t)(nc-sp_sym_str_cap)*sizeof(const char*));
      sp_sym_str_tab=nt;sp_sym_str_cap=nc;
    }
  }
  const char*r=o->d;
  if(id<sp_sym_str_cap){
    if(sp_sym_str_tab[id]){free(o);r=sp_sym_str_tab[id];}   /* another thread won */
    else sp_sym_str_tab[id]=r;
  }
  SP_HEAP_UNLOCK();
  return r;
}

const char *sp_str_keep_copy(const char *s) { return sp_str_retained(sp_str_dup(s)); }
/* A key freezes on insertion, so the copy needs no growth capacity. */
static sp_String *sp_hash_key_new(const char *data, size_t len) {
  return sp_String_new_inline_cap(data, (int64_t)len, (int64_t)len);
}
/* The raw-byte entry (package ABI): data may be any C buffer, with no
   Spinel header or marker byte before it, so nothing here reads data[-1]
   or roots data as a String. sp_hash_key_from_str is the marked-String
   entry, which roots its source and carries a verified cached hash. */
const char *sp_hash_key_from_bytes(const char *data, size_t len, int bin) {
  sp_String *h = sp_hash_key_new(data, len);
  if (bin) { h->binary = 1; sp_fd_publish(h); if (len == 0) sp_fd_mark_ascii7(h); }
  sp_String_freeze(h);
  return h->data;
}
const char *sp_hash_key_from_str(const char *data) {
  size_t len = sp_str_byte_len(data);
  int bin = sp_str_is_binary(data);
  int ascii_name = sp_str_ascii_name(data);
  int a7 = !len || sp_str_is_ascii7(data);
  int valid_nonascii = sp_str_valid_nonascii(data);
  /* the source is read again after the copy allocates, so root it here:
     a caller may hold only the handle, whose payload another thread's
     growth can retire under the allocation's collection */
  SP_GC_ROOT_STR(data);
  /* The probe that led here already hashed the source; hand that hash to
     the frozen copy so its first grow/delete probe does not walk the
     bytes again. The source state is snapshotted before the copy and
     re-read after it: the hash is carried only when the marker, length,
     encoding tag and (for a 0xfd payload) write generation all stand
     unchanged across a byte comparison, and the hash word reads the
     same nonzero value on both sides of it. Any write in between moves
     at least one of those (a 0xfd write bumps the generation; a 0xfe
     write zeroes the hash word), so a carried hash is the hash of the
     bytes copied. A mutable 0xfd payload in the threaded build keeps
     no hash (sp_str_fd_hash_kept) and carries none; a retired view
     keeps its mark generation in the hash word, never a hash. */
  const sp_str_hdr *sh = NULL;
  unsigned char m = 0;
  uint32_t gen1 = 0;
  if (data && sp_str_has_hdr(data)) {
    m = sp_str_marker_load(data);
    if (m != SP_STR_MARKER_RETIRED && (m != SP_STR_MARKER_PAYLOAD || sp_str_fd_hash_kept(data))) {
      sh = ((const sp_str_hdr *)(data - 1)) - 1;
      if (m == SP_STR_MARKER_PAYLOAD) gen1 = sp_str_fd_gen(sh);
#ifdef SP_THREADS
      /* a 0xfe source has no generation counter and its writers update
         the size/length before zeroing the hash, so no stability check
         can tell a raced carry from a clean one: carry only from
         markers that cannot be written (0xf1/0xfa/0xfb, frozen 0xfd) */
      if (m == SP_STR_MARKER_HEAP) sh = NULL;
#endif
    }
  }
  sp_String *h = sp_hash_key_new(data, len);
  h->ascii_name = ascii_name;
  if (bin) { h->binary = 1; sp_fd_publish(h); if (len == 0) sp_fd_mark_ascii7(h); }
  if (a7) sp_fd_mark_ascii7(h);
  else h->valid_nonascii = valid_nonascii;
  sp_String_freeze(h);
  if (sh && sp_str_marker_load(data) == m && sh->len == len &&
      sp_str_is_binary(data) == bin && (m != SP_STR_MARKER_PAYLOAD || sp_str_fd_gen(sh) == gen1)) {
    if (sp_str_fd_hash_kept(h->data)) {
      uint64_t hv1 = sp_str_hash_word_load(sh);
      if (hv1 && memcmp(data, h->data, len) == 0 &&
          sp_str_hash_word_load(sh) == hv1 && sh->len == len &&
          sp_str_is_binary(data) == bin && (m != SP_STR_MARKER_PAYLOAD || sp_str_fd_gen(sh) == gen1) &&
          sp_str_marker_load(data) == m)
        sp_str_hash_word_store((sp_str_hdr *)sp_fd_base(h->data), hv1);
    }
  }
  return h->data;
}

void sp_String_fin(void *p) {
  sp_str_lcache_drop(((sp_String *)p)->data);
  sp_fd_free(sp_fd_base(((sp_String *)p)->data), (size_t)((sp_String *)p)->cap + SP_FD_OVH);
}

SP_NOINLINE sp_String *sp_String_new_static1(unsigned char c) {
  enum { CAP = 1 * 2 + 16 };
  sp_String *r = (sp_String *)sp_gc_alloc_sized(sizeof(sp_String) + SP_FD_OVH + CAP, NULL);
  sp_str_hdr *h = (sp_str_hdr *)(void *)(r + 1);
  char *data = (char *)(h + 1) + 1;
  h->next = (sp_str_hdr *)(void *)r; h->len = c != 0;
  data[-1] = (char)SP_STR_MARKER_PAYLOAD; data[0] = (char)c;
  r->data = data; r->len = c != 0; r->cap = CAP;
  if (c < 0x80) h->size = SP_STR_SIZE_ASCII7;
  else sp_str_lcache_drop(data);
  return r;
}

SP_NOINLINE sp_String *sp_String_new_shared_make(const char *s) {
  if (!s) return NULL;
  if (((const unsigned char *)s)[-1] == SP_STR_MARKER_PAYLOAD) {
    sp_String *o = (sp_String *)(void *)((sp_str_hdr *)sp_fd_base(s))->next;
    if (o) return o;
  }
  int bin = sp_str_is_binary(s);
  int frozen = sp_str_is_frozen_val(s);
  int64_t len = (int64_t)sp_str_byte_len(s);
  int a7 = (len == 0) || sp_str_is_ascii7(s);
  int ascii_name = sp_str_ascii_name(s);
  int valid_nonascii = !a7 && sp_str_valid_nonascii(s);
  sp_String *r = sp_String_new_inline_len(s, len);
  r->ascii_name = ascii_name;
  if (bin) { r->binary = 1; sp_fd_publish(r); }
  if (a7) sp_fd_mark_ascii7(r);
  else r->valid_nonascii = valid_nonascii;
  if (frozen) { sp_gc_hdr *h = (sp_gc_hdr *)((char *)r - sizeof(sp_gc_hdr)); h->frozen = 1; }
  return r;
}

/* The table of spinel_rt.h's String#-@ and #dedup (sp_fstr_table). Allocate
   the copy outside the heap lock and check for a peer's insertion when
   taking the lock again. */
void sp_fstr_mark(sp_fstr_table *t) {
  /* (an entry stays, so a table with no new one has nothing for a minor cycle) */
  if (sp_gc_minor_keeps_marked() && t->marked == t->len) return;
  t->marked = t->len;
  /* (read once: a mark adds no entry, and t could alias what it writes) */
  const char **tab = t->tab;
  size_t cap = t->cap;
  for (size_t i = 0; i < cap; i++) sp_mark_string(tab[i]);
}
static const char *sp_fstr_lookup_as(sp_fstr_table *t, const char *s, int ascii_name) {  /* caller holds the heap lock */
  if (!t->cap) return NULL;
  size_t mask = t->cap - 1, idx = (size_t)(sp_str_hash(s) & mask);
  while (t->tab[idx]) {
    /* keyed by the encoding too, as CRuby's fstring table is: a BINARY
       String's -@ is no UTF-8 one of the same bytes */
    if (sp_str_eq(t->tab[idx], s) && sp_str_is_binary(t->tab[idx]) == sp_str_is_binary(s) &&
        sp_str_ascii_name(t->tab[idx]) == ascii_name)
      return t->tab[idx];
    idx = (idx + 1) & mask;
  }
  return NULL;
}
static const char *sp_fstr_lookup(sp_fstr_table *t, const char *s) {
  return sp_fstr_lookup_as(t, s, sp_str_ascii_name(s));
}
static void sp_fstr_insert(sp_fstr_table *t, const char *f) {  /* caller holds the heap lock */
  if (t->cap == 0 || t->len * 2 >= t->cap) {
    size_t nc = t->cap ? t->cap * 2 : 64;
    const char **ntab = (const char **)calloc(nc, sizeof(const char *));
    if (!ntab) sp_oom_die();
    for (size_t i = 0; i < t->cap; i++) {
      const char *k = t->tab[i];
      if (!k) continue;
      size_t idx = (size_t)(sp_str_hash(k) & (nc - 1));
      while (ntab[idx]) idx = (idx + 1) & (nc - 1);
      ntab[idx] = k;
    }
    free(t->tab); t->tab = ntab; t->cap = nc;
  }
  size_t mask = t->cap - 1, idx = (size_t)(sp_str_hash(f) & mask);
  while (t->tab[idx]) idx = (idx + 1) & mask;
  t->tab[idx] = f; t->len++;
}
/* The unit's frozen literals enter on its first request; every request
   tests for them, so the test is inline and the walk is not. */
static SP_NOINLINE void sp_fzl_intern_all(sp_fstr_table *t, const char *const **lits) {
  for (const char *const *p = *lits; *p; p++)
    if (!sp_fstr_lookup(t, *p)) sp_fstr_insert(t, *p);
  *lits = NULL;
}
static inline void sp_fzl_intern(sp_fstr_table *t, const char *const **lits) {  /* caller holds the heap lock */
  if (SP_UNLIKELY(*lits != NULL)) sp_fzl_intern_all(t, lits);
}
const char *sp_fstr_dedup(sp_fstr_table *t, const char *const **lits, const char *s, int ascii_name) {
  SP_HEAP_LOCK();
  sp_fzl_intern(t, lits);
  const char *hit = sp_fstr_lookup_as(t, s, ascii_name);
  SP_HEAP_UNLOCK();
  if (hit) return hit;
  SP_GC_ROOT_STR(s);
  sp_String *copy = sp_String_freeze(sp_String_new_unfrozen(s));
  copy->ascii_name = ascii_name;
  SP_GC_ROOT(copy);
  const char *f = sp_String_cstr(copy);
  SP_HEAP_LOCK();
  const char *hit2 = sp_fstr_lookup(t, f);  /* another thread may have won the race */
  if (hit2) { SP_HEAP_UNLOCK(); return hit2; }
  sp_fstr_insert(t, f);
  SP_HEAP_UNLOCK();
  return f;
}
const char *sp_fstr_intern(sp_fstr_table *t, const char *const **lits, const char *f) {
  SP_HEAP_LOCK();
  sp_fzl_intern(t, lits);
  const char *hit = sp_fstr_lookup(t, f);
  if (!hit) { sp_fstr_insert(t, f); hit = f; }
  SP_HEAP_UNLOCK();
  return hit;
}

/* The entry of s's bytes and encoding, or NULL: a query that enters only
   the unit's frozen literals, under the heap lock. */
const char *sp_fstr_find(sp_fstr_table *t, const char *const **lits, const char *s) {
  SP_HEAP_LOCK();
  sp_fzl_intern(t, lits);
  const char *hit = sp_fstr_lookup(t, s);
  SP_HEAP_UNLOCK();
  return hit;
}

/* spinel_rt.h's Symbol name cache (sp_sym_name_cache). */
sp_String *sp_sym_name_handle_in(sp_sym_name_cache *c, sp_fstr_table *t, const char *const **lits, sp_sym id) {
  /* Even counted static spellings must enter the encoding-aware
     frozen String table. sp_sym_to_s_frozen preserves embedded NULs. */
  if (id < 0) return sp_String_new_shared(sp_sym_to_s_frozen(id));
  SP_HEAP_LOCK();
  sp_String *hit = id < c->cap ? c->tab[id] : NULL;
  SP_HEAP_UNLOCK();
  if (hit) return hit;
  const char *nm = sp_sym_to_s_frozen(id);
  /* The symbol table already caches by id. Do not populate the static
     address cache for every symbol in the program. */
  sp_String *f = sp_String_new_shared(sp_fstr_dedup(t, lits, nm, sp_str_ascii_only(nm)));
  SP_GC_ROOT(f);
  SP_HEAP_LOCK();
  if (id >= c->cap) {
    sp_int nc = c->cap ? c->cap : 64;
    while (nc <= id) nc *= 2;
    sp_String **nt = (sp_String **)realloc(c->tab, sizeof *nt * (size_t)nc);
    if (!nt) {
      SP_HEAP_UNLOCK();
      sp_raise_cls("NoMemoryError", "failed to grow the Symbol name cache");
      return NULL;
    }
    for (sp_int i = c->cap; i < nc; i++) nt[i] = NULL;
    c->tab = nt; c->cap = nc;
  }
  if (c->tab[id]) f = c->tab[id];   /* another thread's first */
  else { c->tab[id] = f; c->added = 1; }
  SP_HEAP_UNLOCK();
  return f;
}
sp_RbVal sp_sym_missing_name_in(sp_sym_name_cache *c, sp_fstr_table *t, const char *const **lits,
                                sp_int id, sp_int nstatic) {
  if (id < nstatic) return sp_box_sym(id);
  return sp_box_nullable_obj(sp_sym_name_handle_in(c, t, lits, (sp_sym)id), SP_BUILTIN_STRBUF);
}
void sp_sym_name_cache_mark(sp_sym_name_cache *c) {
  if (sp_gc_minor_keeps_marked() && !c->added) return;
  c->added = 0;
  sp_String **tab = c->tab;
  sp_int cap = c->cap;
  for (sp_int i = 0; i < cap; i++)
    if (tab[i]) sp_gc_mark(tab[i]);
}
