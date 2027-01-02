/* lib/sp_enum_str.c -- Enumerators a String handle or an Array backs.

   The Enumerator of a blockless each_char, each_line, each_byte or
   each_codepoint over a shared String, the ones built on it (with_index,
   each_slice, each_cons) and their walk copies: an sp_EnumStr, the
   Enumerator with the fields only they use (lib/sp_enum.h). A unit of its
   own, so that the code no other Enumerator runs changes nothing that
   lib/sp_cold.c compiles. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "sp_alloc.h"
#include "sp_array.h"
#include "sp_str.h"
#include "sp_string.h"
#include "sp_enum.h"
extern SP_NORETURN void sp_raise_stop_iteration(sp_RbVal result);
void sp_Enumerator_scan(void *p);
sp_Enumerator *sp_enum_with_src(sp_Enumerator *e, sp_RbVal src, const char *meth);
sp_PolyArray *sp_str_chars_poly(const char *s);
sp_PolyArray *sp_str_gclusters_poly(const char *s);
sp_PolyArray *sp_enum_items_from(sp_RbVal v);
sp_int sp_enum_ary_len(sp_RbVal a);
sp_RbVal sp_enum_ary_at(sp_RbVal a, sp_int i);
sp_RbVal sp_poly_entry_pair(sp_RbVal key, sp_RbVal value);
sp_bool sp_enum_hash_recv(sp_RbVal v);
sp_bool sp_enum_feed_taken(sp_Enumerator *e, sp_PolyArray *items, sp_int at);
sp_bool sp_enum_hash_holds(sp_RbVal h, sp_int i, sp_RbVal pair);
/* Hash#each snapshots keys and reads values as it yields. Other
   layouts still use an Array of pairs. */
static sp_bool sp_enum_ary_hashed(const sp_EnumStr *t) { return t->ary_hash; }

/* the Enumerator of a blockless each_char, each_line,
   each_byte or each_codepoint over a shared String holds the String (its
   handle, str_h), as CRuby's holds the String object, and reads it when it
   is walked, not when it is made: each walk (a #next run, to_a, a block, a
   regrouping) starts by laying the items out again from the String as it
   is then, and reads a copy of the Enumerator holding them (sp_enum_walk),
   as CRuby's each_char takes a frozen copy at its first step; a walk
   nested in it lays them out again for itself. each_byte's walk reads the
   byte at its cursor, to the length the String has then, as CRuby's does,
   and so does each_codepoint's over a String that was ASCII where the walk
   started. */
static sp_PolyArray *sp_str_each_items(const char *s, unsigned char kind) {
  SP_GC_ROOT_STR(s);
  if (kind == SP_ENUM_STR_CHAR) return sp_str_chars_poly(s);
  if (kind == SP_ENUM_STR_GRAPHEME) return sp_str_gclusters_poly(s);
  if (kind == SP_ENUM_STR_LINE) return sp_str_lines_poly(s);
  if (kind == SP_ENUM_STR_BYTE) {
    if (!s) sp_nil_recv("bytes");
    sp_int n = (sp_int)sp_str_byte_len(s);
    sp_PolyArray *a = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
    for (sp_int i = 0; i < n; i++) a->data[i] = sp_box_int((unsigned char)s[i]);
    a->len = n;
    return a;
  }
  if (!s) sp_nil_recv("codepoints");
  int single = sp_str_encoding_mode_of(s) != SP_STR_UTF8;
  if (!single && !sp_str_valid_encoding(s))
    sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
  size_t bl = sp_str_byte_len(s);
  if (single || sp_str_is_ascii7(s)) {
    sp_int n = (sp_int)bl;
    sp_PolyArray *a = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
    for (sp_int i = 0; i < n; i++) a->data[i] = sp_box_int((unsigned char)s[i]);
    a->len = n;
    return a;
  }
  sp_int n = sp_str_length(s);
  sp_PolyArray *a = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  const char *p = s, *end = s + bl;
  sp_int w = 0;
  while (p < end) {
    uint32_t cp;
    int step = sp_utf8_decode(p, &cp);
    if (p + step > end) step = (int)(end - p);
    a->data[w++] = sp_box_int((sp_int)cp);
    p += step;
  }
  a->len = w;
  return a;
}
/* the handle's bytes as they are now, a String of its own */
static const char *sp_str_each_snapshot(sp_String *h) {
  return sp_str_dup(sp_String_cstr(h));
}
static void sp_EnumStr_scan(void *p) {
  sp_EnumStr *t = (sp_EnumStr *)p;
  sp_Enumerator_scan(p);
  if (t->str_h) sp_gc_mark(t->str_h);
  if (t->str_snap) sp_mark_string(t->str_snap);
  if (t->der_src) sp_gc_mark(t->der_src);
  if (t->der_from) sp_gc_mark(t->der_from);
  if (t->ext) sp_gc_mark(t->ext);
  if (t->run_h) sp_gc_mark(t->run_h);
  if (t->has_ary) { sp_mark_rbval(t->ary); if (t->ary_snap) sp_gc_mark(t->ary_snap); if (t->ary_run) sp_gc_mark(t->ary_run); if (t->ary_win) sp_gc_mark(t->ary_win); }
}
/* A live Enumerator over items, its fields past the Enumerator's zero-filled
   (sp_gc_alloc), laid out as sp_Enumerator_new_from_items lays one out */
static sp_Enumerator *sp_enum_str_new(sp_PolyArray *items) {
  SP_GC_ROOT(items);
  sp_EnumStr *t = (sp_EnumStr *)sp_gc_alloc(sizeof(sp_EnumStr), NULL, sp_EnumStr_scan);
  sp_Enumerator *e = &t->e;
  e->items = NULL; e->size = sp_box_nil(); e->feed = sp_box_nil(); e->gen_result = sp_box_nil(); e->source = sp_box_nil(); e->meth = SPL("each");
  e->str_tail = TRUE; e->live = TRUE;
  e->walk_buf = items; e->walk_done = TRUE;
  return e;
}
sp_Enumerator *sp_enum_str_dup(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *d = (sp_EnumStr *)sp_gc_alloc(sizeof(sp_EnumStr), NULL, sp_EnumStr_scan);
  *d = *sp_enum_str(e);
  return &d->e;
}
/* (a String that has not changed since the items were laid out keeps them:
   comparing its bytes costs far less than laying them out again) */
static void sp_enum_der_refill(sp_Enumerator *e);
void sp_enum_str_refill(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  if (t->der_src) { sp_enum_der_refill(e); return; }
  sp_String *h = (sp_String *)t->str_h;
  const char *old = t->str_snap;
  if (old && sp_str_byte_len(old) == sp_String_length(h) &&
      sp_str_encoding_mode_of(sp_String_cstr(h)) == sp_str_encoding_mode_of(old) &&
      memcmp(old, sp_String_cstr(h), (size_t)sp_String_length(h)) == 0)
    return;
  const char *s = sp_str_each_snapshot(h);
  SP_GC_ROOT_STR(s);
  sp_PolyArray *items = sp_str_each_items(s, t->str_kind);
  sp_gc_wb((void *)e);
  e->walk_buf = items;
  t->str_snap = s;
  e->str_bytewise = t->str_kind == SP_ENUM_STR_BYTE || (t->str_kind == SP_ENUM_STR_CODEPOINT && (sp_str_ascii_name(s) || sp_str_ascii_only(s)));
}
/* The Enumerator of a blockless each_codepoint over a String whose UTF-8 is
   broken where it is made: a walk yields the codepoints ahead of the broken
   bytes and raises at the step that reaches them, as CRuby's does. Each walk
   reads the String as it is at its first step. */
typedef struct {
  sp_EnumDirect direct;
  sp_String *h;
  const char *s;      /* a run's: the bytes it reads */
  sp_IntArray *cps;   /* ...and their codepoints (sp_str_codepoints_to_broken) */
  sp_int at;
} sp_CodepointRun;
static void sp_codepoint_run_scan(void *p) {
  sp_CodepointRun *run = (sp_CodepointRun *)p;
  sp_mark_rbval(run->direct.last);
  if (run->h) sp_gc_mark(run->h);
  if (run->s) sp_mark_string(run->s);
  if (run->cps) sp_gc_mark(run->cps);
}
static sp_EnumRunStep sp_codepoint_run_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_CodepointRun *run = (sp_CodepointRun *)direct;
  SP_GC_ROOT(run);
  if (!run->cps) {
    const char *s = sp_str_each_snapshot(run->h);
    SP_GC_ROOT_STR(s);
    sp_IntArray *cps = sp_str_codepoints_to_broken(s);
    sp_gc_wb((void *)run);
    run->s = s; run->cps = cps;
  }
  if (run->at < sp_IntArray_length(run->cps)) {
    sp_int cp = sp_IntArray_get(run->cps, run->at++);
    /* (-1 marks the broken bytes) */
    if (cp < 0) sp_raise_cls("ArgumentError", SPL("invalid byte sequence in UTF-8"));
    *out = sp_box_int(cp);
    return SP_ENUM_RUN_YIELD;
  }
  *out = sp_box_obj(run->h, SP_BUILTIN_STRBUF);
  return SP_ENUM_RUN_RETURN;
}
static sp_EnumDirect *sp_codepoint_run_fresh(sp_EnumDirect *direct) {
  SP_GC_ROOT(direct);
  sp_CodepointRun *run = (sp_CodepointRun *)sp_gc_alloc(sizeof *run, NULL, sp_codepoint_run_scan);
  *run = (sp_CodepointRun){.direct = {.fresh = sp_codepoint_run_fresh, .pull = sp_codepoint_run_pull}, .h = ((sp_CodepointRun *)direct)->h};
  return &run->direct;
}
/* ...its #size: the String's characters now. FALSE for another Enumerator */
sp_bool sp_enum_codepoint_size(sp_Enumerator *e, sp_int *n) {
  sp_EnumDirect *direct = (sp_EnumDirect *)e->gen_cap;
  if (!direct || direct->pull != sp_codepoint_run_pull) return FALSE;
  sp_String *h = ((sp_CodepointRun *)direct)->h;
  *n = h->binary ? (sp_int)sp_String_length(h) : sp_str_length(sp_String_cstr(h));
  return TRUE;
}
sp_Enumerator *sp_enum_str_each_h(sp_String *h, const char *meth) {
  SP_GC_ROOT(h);
  if (!h) sp_nil_recv(meth);
  unsigned char kind = strcmp(meth, "each_char") == 0 ? SP_ENUM_STR_CHAR
                     : strcmp(meth, "each_line") == 0 ? SP_ENUM_STR_LINE
                     : strcmp(meth, "each_byte") == 0 ? SP_ENUM_STR_BYTE
                     : strcmp(meth, "each_grapheme_cluster") == 0 ? SP_ENUM_STR_GRAPHEME : SP_ENUM_STR_CODEPOINT;
  const char *s = sp_str_each_snapshot(h);
  SP_GC_ROOT_STR(s);
  if (kind == SP_ENUM_STR_CODEPOINT && sp_str_encoding_mode_of(s) == SP_STR_UTF8 && !sp_str_valid_encoding(s)) {
    sp_CodepointRun *saved = (sp_CodepointRun *)sp_gc_alloc(sizeof *saved, NULL, sp_codepoint_run_scan);
    SP_GC_ROOT(saved);
    *saved = (sp_CodepointRun){.direct = {.fresh = sp_codepoint_run_fresh, .pull = sp_codepoint_run_pull}, .h = h};
    return sp_enum_with_src(sp_Enumerator_new_direct(&saved->direct, sp_box_nil()), sp_box_obj(h, SP_BUILTIN_STRBUF), meth);
  }
  sp_Enumerator *e = sp_enum_str_new(sp_str_each_items(s, kind));
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  t->str_h = h; t->str_kind = kind; t->str_snap = s;
  e->str_bytewise = kind == SP_ENUM_STR_BYTE || (kind == SP_ENUM_STR_CODEPOINT && (sp_str_ascii_name(s) || sp_str_ascii_only(s)));
  return sp_enum_with_src(e, sp_box_obj(h, SP_BUILTIN_STRBUF), meth);
}
/* The items of an Enumerator built on one whose items are laid out at each
   walk (sp_enum_derive), from those items: [item, index] pairs counted
   from the offset, or the groups of each_slice / each_cons. */
static sp_PolyArray *sp_enum_der_items(sp_PolyArray *src, unsigned char kind, sp_int arg) {
  SP_GC_ROOT(src);
  sp_int len = src ? src->len : 0;
  sp_int out_len = kind == SP_ENUM_DER_PAIRS ? len
                 : kind == SP_ENUM_DER_SLICES ? (len > 0 ? (len - 1) / arg + 1 : 0)
                 : (len >= arg ? len - arg + 1 : 0);
  sp_PolyArray *out = out_len > 0 ? sp_PolyArray_new_cap(out_len) : sp_PolyArray_new();
  SP_GC_ROOT(out);
  if (kind == SP_ENUM_DER_PAIRS) {
    for (sp_int i = 0; i < len; i++) {
      sp_PolyArray *pair = sp_PolyArray_new();
      pair->data[0] = src->data[i];
      pair->data[1] = sp_box_int(arg + i);
      pair->len = 2;
      sp_PolyArray_push(out, sp_box_poly_array(pair));
    }
    return out;
  }
  /* (`len - i` keeps every sum in range for a large group size) */
  for (sp_int i = 0; i < len; i++) {
    if (kind == SP_ENUM_DER_CONS && len - i < arg) break;
    sp_int lim = len - i < arg ? len : i + arg;
    sp_int glen = lim - i;
    sp_PolyArray *g = glen > 0 ? sp_PolyArray_new_cap(glen) : sp_PolyArray_new();
    if (glen > 0) memcpy(g->data, src->data + i, sizeof(sp_RbVal) * (size_t)glen);
    g->len = glen;
    sp_PolyArray_push(out, sp_box_poly_array(g));
    if (kind == SP_ENUM_DER_SLICES) { if (len - i <= arg) break; i += arg - 1; }
  }
  return out;
}
static void sp_enum_der_refill(sp_Enumerator *e) {
  sp_EnumStr *t = sp_enum_str(e);
  sp_Enumerator *src = (sp_Enumerator *)t->der_src;
  sp_enum_str_refill(src);
  sp_PolyArray *from = src->walk_buf;
  if (from == t->der_from) return;
  sp_PolyArray *items = sp_enum_der_items(from, t->der_kind, t->der_arg);
  sp_gc_wb((void *)e);
  e->walk_buf = items;
  t->der_from = from;
}
sp_Enumerator *sp_enum_derive(sp_Enumerator *e, unsigned char kind, sp_int arg) {
  SP_GC_ROOT(e);
  if (kind != SP_ENUM_DER_PAIRS && arg < 1)
    sp_raise_cls("ArgumentError", kind == SP_ENUM_DER_CONS ? "invalid size" : "invalid slice size");
  sp_enum_str_refill(e);
  sp_PolyArray *from = e->walk_buf;
  sp_Enumerator *r = sp_enum_str_new(sp_enum_der_items(from, kind, arg));
  SP_GC_ROOT(r);
  sp_EnumStr *t = sp_enum_str(r);
  t->der_src = e; t->der_from = from; t->der_kind = kind; t->der_arg = arg;
  /* (inspected as built on e, as CRuby nests it) */
  r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR); r->has_src = TRUE;
  r->yields_pair = kind == SP_ENUM_DER_PAIRS;
  const char *m = kind == SP_ENUM_DER_PAIRS ? SPL("with_index")
                : sp_sprintf(kind == SP_ENUM_DER_CONS ? "each_cons(%lld)" : "each_slice(%lld)", (long long)arg);
  /* (the name is a String of its own, young where r aged while it was made) */
  sp_gc_wb((void *)r);
  r->meth = m;
  sp_enum_inherit_size(r, e);
  return r->size_own == 3 && kind != SP_ENUM_DER_PAIRS ? sp_enum_own_windows(r, e->size, arg, kind == SP_ENUM_DER_CONS) : r;
}
/* The items of an Enumerator over an Array (sp_enum_ary_new), from the
   Array's elements: those, from the last one for reverse_each, or as
   sp_enum_der_items pairs or groups them */
static sp_PolyArray *sp_enum_ary_layout(sp_PolyArray *snap, unsigned char kind, sp_int arg) {
  if (kind == SP_ENUM_ARY_EACH) return snap;
  if (kind == SP_ENUM_ARY_PAIRS || kind == SP_ENUM_ARY_SLICES || kind == SP_ENUM_ARY_CONS) return sp_enum_der_items(snap, kind, arg);
  SP_GC_ROOT(snap);
  if (kind == SP_ENUM_ARY_INDEX || kind == SP_ENUM_ARY_KEY || kind == SP_ENUM_ARY_VALUE) {
    /* (the snapshot of a Hash holds its pairs) */
    sp_PolyArray *a = snap->len > 0 ? sp_PolyArray_new_cap(snap->len) : sp_PolyArray_new();
    for (sp_int i = 0; i < snap->len; i++)
      a->data[i] = kind == SP_ENUM_ARY_INDEX ? sp_box_int(i) : ((sp_PolyArray *)snap->data[i].v.p)->data[kind == SP_ENUM_ARY_VALUE];
    a->len = snap->len;
    return a;
  }
  if (kind == SP_ENUM_ARY_BSEARCH) {
    /* (the elements a search visits when every answer is nil: the middle of the upper half each time) */
    sp_PolyArray *seen = sp_PolyArray_new(); SP_GC_ROOT(seen);
    for (sp_int lo = 0; lo < snap->len; ) {
      sp_int mid = lo + (snap->len - lo) / 2;
      sp_PolyArray_push(seen, snap->data[mid]);
      lo = mid + 1;
    }
    return seen;
  }
  sp_int n = snap->len;
  sp_PolyArray *a = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  for (sp_int i = 0; i < n; i++) a->data[i] = snap->data[n - 1 - i];
  a->len = n;
  return a;
}
/* The Enumerator of a blockless each, reverse_each, each_with_index,
   each_index, each_slice or each_cons over an Array (and of a blockless map, select or
   another name that walks as each does) holds the Array, as CRuby's does,
   and reads it when it is walked, not when it is made. Its items are laid
   out at once, as any materialized Enumerator's are, from the elements
   kept with them (ary_snap), and laid out again when a walk or a #next run
   starts (sp_enum_prepare_run, sp_enum_walk) and the Array no longer holds
   those elements; its #size counts from the Array's length
   (sp_enum_ary_size). */
sp_Enumerator *sp_enum_ary_new(sp_RbVal arr, unsigned char kind, sp_int arg, const char *meth) {
  SP_GC_ROOT_RBVAL(arr); SP_GC_ROOT_STR(meth);
  sp_PolyArray *snap = sp_enum_items_from(arr);
  SP_GC_ROOT(snap);
  sp_PolyArray *items = sp_enum_ary_layout(snap, kind, arg);
  SP_GC_ROOT(items);
  sp_EnumStr *t = (sp_EnumStr *)sp_gc_alloc(sizeof(sp_EnumStr), NULL, sp_EnumStr_scan);
  sp_Enumerator *e = &t->e;
  e->items = items; e->size = sp_box_nil(); e->feed = sp_box_nil(); e->gen_result = sp_box_nil();
  e->source = arr; e->meth = meth; e->str_tail = TRUE;
  e->yields_pair = kind == SP_ENUM_ARY_PAIRS;
  t->ary = arr; t->ary_snap = snap; t->ary_kind = kind; t->ary_arg = arg; t->has_ary = TRUE;
  t->ary_hash = sp_enum_hash_recv(arr);
  return e;
}
/* (an element is the same one when its box is: a String or an object by
   its handle, a number by its bits) */
static sp_bool sp_enum_ary_same(sp_RbVal a, sp_RbVal b) {
  return a.tag == b.tag && a.cls_id == b.cls_id && a.v.i == b.v.i;
}
/* (the Array no longer holds the elements the items were laid out from, or
   a #next run that ended left its own items in their place) */
static sp_bool sp_enum_ary_changed(sp_EnumStr *t) {
  sp_PolyArray *s = t->ary_snap;
  sp_int len = sp_enum_ary_len(t->ary);
  if (!s || s->len != len) return TRUE;
  if (sp_enum_ary_hashed(t)) {
    for (sp_int i = 0; i < len; i++) if (!sp_enum_hash_holds(t->ary, i, s->data[i])) return TRUE;
    return FALSE;
  }
  for (sp_int i = 0; i < len; i++)
    if (!sp_enum_ary_same(s->data[i], sp_enum_ary_at(t->ary, i))) return TRUE;
  return FALSE;
}
static void sp_enum_ary_sync(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  if (!sp_enum_ary_changed(t)) return;
  sp_PolyArray *snap = sp_enum_items_from(t->ary);
  SP_GC_ROOT(snap);
  sp_PolyArray *items = sp_enum_ary_layout(snap, t->ary_kind, t->ary_arg);
  sp_gc_wb((void *)e);
  t->ary_snap = snap; e->items = items;
}
/* A copy of e at its start, with no #next run of its own */
sp_Enumerator *sp_enum_ary_rewound(sp_Enumerator *e) {
  e = sp_enum_str_dup(e);
  e->cursor = 0; e->peeked = FALSE; e->peek_val = sp_box_nil(); e->gen_finished = FALSE; sp_enum_run_clear(e);
  e->feed = sp_box_nil(); e->has_feed = FALSE;
  sp_enum_str(e)->ext = NULL;
  sp_enum_str(e)->ary_run = NULL; sp_enum_str(e)->ary_win = NULL; sp_enum_str(e)->ary_live = FALSE;
  return e;
}
/* The Enumerator a walk reads: e, its items laid out again where the Array
   has changed, or, while a #next run of e's is under way or has ended, a
   copy laid out from the Array, so the walk leaves that run's items alone */
sp_Enumerator *sp_enum_ary_walk(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  if (!t->has_ary) return e;
  if (sp_enum_ary_hashed(t)) {
    /* (a walk of a Hash's pairs holds them in a copy of its own: one nested in it, or a #next in its block, lays e's
       out again) */
    if (e->cursor == 0 && !e->peeked && !e->gen_finished) sp_enum_ary_sync(e);
    e = sp_enum_ary_rewound(e);
    sp_enum_ary_sync(e);
    return e;
  }
  if (!sp_enum_ary_changed(t)) return e;
  if (e->cursor > 0 || e->peeked || e->gen_finished) {
    e = sp_enum_ary_rewound(e);
  }
  sp_enum_ary_sync(e);
  return e;
}
sp_Enumerator *sp_enum_hash_each_run(sp_Enumerator *e);
sp_bool sp_enum_hash_each(sp_Enumerator *e) {
  if (!e || !e->str_tail) return FALSE;
  sp_EnumStr *t = sp_enum_str(e);
  if (!t->has_ary || !t->ary_hash || !e->meth) return FALSE;
  if (t->ary_kind == SP_ENUM_ARY_KEY || t->ary_kind == SP_ENUM_ARY_VALUE) return TRUE;
  if (t->ary_kind == SP_ENUM_ARY_PAIRS) return !strcmp(e->meth, "each_with_index");
  return t->ary_kind == SP_ENUM_ARY_EACH &&
         (!strcmp(e->meth, "each") || !strcmp(e->meth, "each_pair") || !strcmp(e->meth, "each_entry") ||
          !strcmp(e->meth, "map") || !strcmp(e->meth, "collect"));
}
/* External pulls and feed share a cursor, even before the first yield.
   Internal walks still get a fresh run. */
sp_Enumerator *sp_enum_hash_cursor(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  if (!t->ext) {
    sp_Enumerator *run = sp_enum_hash_each_run(e);
    sp_gc_wb(e);
    t->ext = run;
  }
  return t->ext;
}
sp_Enumerator *sp_enum_ary_prepare(sp_Enumerator *e) {
  if (sp_enum_hash_each(e)) return sp_enum_hash_each_run(e);
  return sp_enum_ary_run(e);
}
static sp_RbVal sp_enum_ary_item(sp_EnumStr *t, sp_int i) {
  if (t->ary_kind == SP_ENUM_ARY_INDEX) return sp_box_int(i);
  sp_RbVal v = sp_enum_ary_at(t->ary, i);
  if (t->ary_kind != SP_ENUM_ARY_PAIRS) return v;
  SP_GC_ROOT_RBVAL(v);
  return sp_poly_entry_pair(v, sp_box_int(t->ary_arg + i));
}
/* A block walk has its own cursor. Never advance the Enumerator's #next
   cursor or consume its pending peek. Other layouts use their items. */
int sp_enum_ary_step(sp_Enumerator *e, sp_int *cursor, sp_RbVal *out) {
  sp_EnumStr *t = sp_enum_str(e);
  if (!t->has_ary || t->ary_hash ||
      (t->ary_kind != SP_ENUM_ARY_EACH && t->ary_kind != SP_ENUM_ARY_INDEX && t->ary_kind != SP_ENUM_ARY_PAIRS)) return -1;
  if (*cursor >= sp_enum_ary_len(t->ary)) return 0;
  *out = sp_enum_ary_item(t, (*cursor)++);
  return 1;
}
/* A copy of an Enumerator over an Array for a walk of its own that reads the Array with sp_enum_ary_pull, or NULL */
sp_Enumerator *sp_enum_ary_fresh(sp_Enumerator *e) {
  if (!e->str_tail || !sp_enum_str(e)->has_ary || sp_enum_ary_hashed(sp_enum_str(e))) return NULL;
  return sp_enum_ary_rewound(e);
}
/* The run of e a block's walk pulls (sp_enum_prepare_run): over an Array's slices, windows or elements from its end a
   copy that reads each element when its turn comes, as sp_enum_ary_step does for the rest, so one the block adds is
   walked and one it removes is not */
sp_Enumerator *sp_enum_ary_run(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  sp_bool own = t->ary_kind == SP_ENUM_ARY_SLICES || t->ary_kind == SP_ENUM_ARY_CONS || t->ary_kind == SP_ENUM_ARY_REV;
  sp_Enumerator *run = t->ary_live || !own ? NULL : sp_enum_ary_fresh(e);
  if (!run) return sp_enum_ary_walk(e);
  sp_enum_str(run)->ary_live = TRUE;
  return run;
}
/* ...its next step: 1 with the value in *out, 0 at the end, -1 where run is no such copy */
int sp_enum_ary_run_step(sp_Enumerator *run, sp_RbVal *out) {
  sp_EnumStr *t = sp_enum_str(run);
  if (!t->ary_live) return -1;
  /* (reverse_each's steps past the first, whose walk keeps no items) */
  if (t->ary_kind == SP_ENUM_ARY_REV && run->cursor > 1 && !t->ary_run && !run->gen_finished) {
    sp_int at = run->cursor - 1, len = sp_enum_ary_len(t->ary);
    if (at <= len) { run->cursor = at; *out = sp_enum_ary_at(t->ary, at - 1); return 1; }
  }
  return sp_enum_ary_pull(run, FALSE, out);
}
/* The #size of an Enumerator over an Array, from the Array's length now,
   as CRuby's size functions count it: the elements, or the slices or
   windows they make */
sp_int sp_enum_ary_size(sp_Enumerator *e) {
  sp_EnumStr *t = sp_enum_str(e);
  sp_int len = sp_enum_ary_len(t->ary), n = t->ary_arg;
  if (t->ary_kind == SP_ENUM_ARY_SLICES) return len > 0 ? (len - 1) / n + 1 : 0;
  if (t->ary_kind == SP_ENUM_ARY_CONS) return len >= n ? len - n + 1 : 0;
  return len;
}
/* A #next run over an Array, as CRuby's each and reverse_each step from
   their Fiber: each (and each_with_index, with_index over each, which pair
   each element with its index counted from the offset) reads the element
   at its cursor while the cursor is below the length the Array has then;
   reverse_each starts from the length at its first step and, after each
   step, comes back to the length when the Array has shrunk below the index
   it read (rb_ary_reverse_each). Its cursor is that index plus one, 0
   before the first step. A #peek's item is the step the run took, which
   the next #next answers. A run whose walk answers by its values (map,
   reject, ...) keeps what it yields (ary_run), which become the items at
   its end, so StopIteration#result is what the walk answers over them. */
/* (a walk whose StopIteration#result is the Array whatever it yielded keeps
   nothing of its run) */
static sp_bool sp_enum_ary_answers_source(sp_Enumerator *e) {
  const char *m = e->meth;
  return m && (!strcmp(m, "each") || !strcmp(m, "reverse_each") || !strcmp(m, "each_entry") || !strcmp(m, "each_index") ||
               (!strcmp(m, "each_with_index") && !(e->source.tag == SP_TAG_OBJ && e->source.cls_id == SP_BUILTIN_ENUMERATOR)) ||
               !strncmp(m, "each_slice", 10) || !strncmp(m, "each_cons", 9));
}
sp_RbVal sp_enum_next_item(sp_Enumerator *e);
sp_RbVal sp_enum_peek_item(sp_Enumerator *e);
/* Is e over an Array, with a walk that answers the Array? */
sp_bool sp_enum_ary_streams(sp_Enumerator *e) {
  return e->str_tail && sp_enum_str(e)->has_ary && !sp_enum_ary_hashed(sp_enum_str(e)) && sp_enum_ary_answers_source(e);
}
sp_bool sp_enum_ary_pull(sp_Enumerator *e, sp_bool peek, sp_RbVal *out) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  if (!t->has_ary) return FALSE;
  if (sp_enum_ary_hashed(t)) {
    if (sp_enum_hash_each(e)) {
      sp_Enumerator *run = sp_enum_hash_cursor(e);
      *out = peek ? sp_enum_peek_item(run) : sp_enum_next_item(run);
      return TRUE;
    }
    if (e->cursor == 0 && !e->peeked && !e->gen_finished) sp_enum_ary_sync(e);
    return FALSE;
  }
  unsigned char k = t->ary_kind;
  if (e->peeked) {
    if (!peek) e->peeked = FALSE;
    *out = e->peek_val;
    return TRUE;
  }
  if (e->gen_finished) return FALSE;
  if (e->cursor > 0 && (e->has_feed || e->gen_result.tag != SP_TAG_NIL)) {
    /* (an answer that turns the search is not followed) */
    if (k == SP_ENUM_ARY_BSEARCH && e->has_feed && e->feed.tag != SP_TAG_NIL && !(e->feed.tag == SP_TAG_BOOL && !e->feed.v.b))
      sp_raise_cls("NotImplementedError", "feed to the Enumerator of a blockless bsearch_index");
    if (sp_enum_feed_taken(e, t->ary_run, t->ary_run ? t->ary_run->len - 1 : -1)) return FALSE;
  }
  if (e->cursor == 0) {
    sp_PolyArray *r = sp_enum_ary_answers_source(e) ? NULL : sp_PolyArray_new(); SP_GC_ROOT(r);
    sp_PolyArray *w = k == SP_ENUM_ARY_CONS ? sp_PolyArray_new() : NULL;
    sp_gc_wb((void *)e); t->ary_run = r; t->ary_win = w;
  }
  sp_int len = sp_enum_ary_len(t->ary), i = -1;
  sp_RbVal v = sp_box_nil();
  if (k == SP_ENUM_ARY_SLICES || k == SP_ENUM_ARY_CONS) {
    /* (each_slice and each_cons read the elements as each does, a group
       at a time: a slice once it is full or the Array has ended, a window
       of the last n read once there are n) */
    sp_PolyArray *g = NULL;
    if (k == SP_ENUM_ARY_SLICES) {
      while (e->cursor < sp_enum_ary_len(t->ary) && (!g || g->len < t->ary_arg)) {
        sp_RbVal x = sp_enum_ary_at(t->ary, e->cursor++);
        if (!g) { SP_GC_ROOT_RBVAL(x); g = sp_PolyArray_new(); SP_GC_ROOT(g); }
        sp_PolyArray_push(g, x);
      }
      /* (each has ended once a slice is short: one its block adds after that is not read) */
      if (g && g->len < t->ary_arg) e->cursor = INTPTR_MAX;
    }
    else {
      sp_PolyArray *w = t->ary_win;
      SP_GC_ROOT(w);
      while (!g && e->cursor < sp_enum_ary_len(t->ary)) {
        sp_PolyArray_push(w, sp_enum_ary_at(t->ary, e->cursor++));
        if (w->len > t->ary_arg) { memmove(w->data, w->data + 1, sizeof(sp_RbVal) * (size_t)(w->len - 1)); w->len--; }
        if (w->len == t->ary_arg) {
          g = sp_PolyArray_new_cap(w->len); SP_GC_ROOT(g);
          memcpy(g->data, w->data, sizeof(sp_RbVal) * (size_t)w->len); g->len = w->len;
        }
      }
    }
    if (g) { i = 0; v = sp_box_poly_array(g); }
  }
  else if (k == SP_ENUM_ARY_REV) {
    sp_int at = e->cursor == 0 ? len : e->cursor - 1;
    if (at > len) at = len;
    if (at > 0) { i = at - 1; e->cursor = at; }
  }
  else if (k == SP_ENUM_ARY_BSEARCH) {
    /* (the search keeps the length it starts with) */
    if (e->cursor == 0) t->ary_arg = len;
    if (e->cursor < t->ary_arg) { i = e->cursor + (t->ary_arg - e->cursor) / 2; e->cursor = i + 1; }
  }
  else if (e->cursor < len) i = e->cursor++;
  if (i < 0) {
    sp_gc_wb((void *)e);
    if (t->ary_run) e->items = t->ary_run;
    t->ary_run = NULL; t->ary_win = NULL; t->ary_snap = NULL;
    e->cursor = e->items->len; e->gen_finished = TRUE;
    e->has_feed = FALSE; e->feed = sp_box_nil();
    return FALSE;
  }
  if (k != SP_ENUM_ARY_SLICES && k != SP_ENUM_ARY_CONS) v = sp_enum_ary_item(t, i);
  SP_GC_ROOT_RBVAL(v);
  if (t->ary_run) sp_PolyArray_push(t->ary_run, v);
  if (peek) { sp_gc_wb((void *)e); e->peek_val = v; e->peeked = TRUE; }
  *out = v;
  return TRUE;
}
/* What a with_index over an Array's Enumerator src answers at the end of
   its #next run e: src's walk over the elements the run paired */
sp_Enumerator *sp_enum_ary_run_source(sp_Enumerator *e, sp_Enumerator *src) {
  SP_GC_ROOT(e); SP_GC_ROOT(src);
  sp_EnumStr *t = sp_enum_str(e);
  if (!t->has_ary || t->ary_kind != SP_ENUM_ARY_PAIRS || !e->gen_finished || t->ary_snap || !e->items ||
      !src->str_tail || !sp_enum_str(src)->has_ary) return src;
  sp_int n = e->items->len;
  sp_PolyArray *els = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  for (sp_int i = 0; i < n; i++) els->data[i] = ((sp_PolyArray *)e->items->data[i].v.p)->data[0];
  els->len = n;
  SP_GC_ROOT(els);
  sp_Enumerator *d = sp_enum_str_dup(src);
  d->items = els;
  return d;
}
/* See sp_enum.h. The copy is no live Enumerator: nothing lays its items out
   again, and it has no #next run of its own. */
sp_Enumerator *sp_enum_walk_copy(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_enum_str_refill(e);
  sp_Enumerator *w = sp_enum_str_dup(e);
  sp_EnumStr *t = sp_enum_str(w);
  w->items = e->walk_buf; w->walk_buf = NULL; w->walk_done = FALSE; w->walk_next = 0; w->walk_base = 0;
  w->live = FALSE; t->der_src = NULL; t->der_from = NULL;
  t->ext = NULL; t->ext_done = FALSE; w->cursor = 0; w->gen_finished = FALSE; sp_enum_run_clear(w); w->peeked = FALSE; w->peek_val = sp_box_nil(); t->run_h = NULL;
  return w;
}
/* #next and #peek of a live Enumerator, from the materialized paths
   (which read its run's items while there are any): a run of its own, from
   a walk copy made at the first step (ext). A run over items reads them
   through `items` from then on; a bytewise one reads the String's byte at
   the cursor, its #peek's item being the next #next's. A run that ended
   stays ended until #rewind. */
sp_RbVal sp_enum_live_step(sp_Enumerator *e, sp_bool peek) {
  sp_EnumStr *t = sp_enum_str(e);
  if (e->peeked) {
    /* (a bytewise #peek's item, whose step a #next takes) */
    if (!peek) { e->peeked = FALSE; e->cursor++; t->run_h = sp_enum_str((sp_Enumerator *)t->ext)->str_h; }
    return e->peek_val;
  }
  if (t->ext_done) { t->run_h = NULL; sp_raise_stop_iteration(e->source); }
  if (!t->ext) {
    SP_GC_ROOT(e);
    sp_Enumerator *w = sp_enum_walk_copy(e);
    sp_gc_wb((void *)e);
    t->ext = w;
    if (!w->str_bytewise) e->items = w->items;
    else t->run_h = sp_enum_str(w)->str_h;
  }
  sp_Enumerator *w = (sp_Enumerator *)t->ext;
  sp_RbVal v;
  if (!w->str_bytewise) {
    if (!e->items || e->cursor >= e->items->len) {
      t->ext_done = TRUE; e->gen_finished = TRUE;
      if (e->has_feed) { e->has_feed = FALSE; e->feed = sp_box_nil(); }
      sp_raise_stop_iteration(e->source);
    }
    v = e->items->data[e->cursor];
    if (!peek) e->cursor++;
    return v;
  }
  if (!sp_enum_str_byte_at(w, e->cursor, &v)) {
    t->ext_done = TRUE; e->gen_finished = TRUE; t->run_h = NULL;
    if (e->has_feed) { e->has_feed = FALSE; e->feed = sp_box_nil(); }
    sp_raise_stop_iteration(e->source);
  }
  if (peek) { sp_gc_wb((void *)e); e->peek_val = v; e->peeked = TRUE; t->run_h = NULL; }
  else e->cursor++;
  return v;
}
/* #next of a live Enumerator: a bytewise run's step is the byte at the
   cursor, read here, at the cost of a call from sp_Enumerator_next */
sp_RbVal sp_enum_live_next(sp_Enumerator *e) {
  sp_String *h = (sp_String *)sp_enum_str(e)->run_h;
  if (h && e->cursor < sp_String_length(h)) return sp_box_int((unsigned char)sp_String_cstr(h)[e->cursor++]);
  return sp_enum_live_step(e, FALSE);
}
/* #rewind of a live Enumerator: its run ends */
void sp_enum_live_rewind(sp_Enumerator *e) {
  sp_EnumStr *t = sp_enum_str(e);
  t->ext = NULL; t->ext_done = FALSE; e->peeked = FALSE; e->items = NULL; t->run_h = NULL;
}
static sp_int sp_enum_live_count(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_EnumStr *t = sp_enum_str(e);
  if (t->der_src) {
    sp_int n = sp_enum_live_count((sp_Enumerator *)t->der_src);
    if (t->der_kind == SP_ENUM_DER_PAIRS) return n;
    if (t->der_kind == SP_ENUM_DER_SLICES) return n > 0 ? (n - 1) / t->der_arg + 1 : 0;
    return n >= t->der_arg ? n - t->der_arg + 1 : 0;
  }
  if (t->str_h) {
    sp_String *h = (sp_String *)t->str_h;
    if (t->str_kind == SP_ENUM_STR_BYTE) return (sp_int)sp_String_length(h);
    /* each_char and each_codepoint count characters directly from the handle,
       without snapshotting or materializing the items (a broken UTF-8 String's
       codepoints raise only when walked) */
    if (t->str_kind == SP_ENUM_STR_CHAR || t->str_kind == SP_ENUM_STR_CODEPOINT)
      return h->binary ? (sp_int)sp_String_length(h) : sp_str_length(sp_String_cstr(h));
  }
  sp_enum_str_refill(e);
  return e->walk_buf ? e->walk_buf->len : 0;
}
/* #size of a live Enumerator: the String's count now, nil for each_line
   (sp_Enumerator_size returns earlier for it), as CRuby counts no lines
   without walking them */
sp_RbVal sp_enum_live_size(sp_Enumerator *e) {
  return sp_box_int(sp_enum_live_count(e));
}
/* The Enumerator of a blockless each_codepoint over a String that is no
   handle: its codepoints laid out now, as each_byte's are; a broken UTF-8
   String's raise where they are walked, so it takes the handle's
   Enumerator (sp_enum_str_each_h). */
sp_Enumerator *sp_Enumerator_new_from(sp_RbVal arr);
sp_Enumerator *sp_enum_str_codepoints(const char *s, sp_RbVal src, const char *meth) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_RBVAL(src);
  if (s && sp_str_encoding_mode_of(s) == SP_STR_UTF8 && !sp_str_valid_encoding(s))
    return sp_enum_str_each_h(sp_String_new_len(s, (int64_t)sp_str_byte_len(s)), meth);
  return sp_enum_with_src(sp_Enumerator_new_from(sp_box_int_array(sp_str_codepoints(s))), src, meth);
}
