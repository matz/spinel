#ifndef SP_INSPECT_H
#define SP_INSPECT_H
/* sp_inspect.h -- generic container #inspect, split out of spinel_rt.h.

   sp_inspect_container formats a boxed array or hash in Ruby #inspect form,
   walking it through the generic sp_json_* / sp_poly_inspect_fn hooks (sp_gc.h)
   and building the result with sp_String (sp_string.h). The per-type inspect
   helpers in spinel_rt.h are now one-line wrappers that box their receiver and
   call this, so all the inspect string-building compiles once in the archive
   rather than in every generated TU. */
#include "sp_gc.h"   /* sp_RbVal */
#include <string.h>  /* memcpy for lossless sp_RbVal bit extraction */

const char *sp_inspect_container(sp_RbVal v);

/* ---- the default Object#inspect: a program's table, one walk ----
 *
 * The generated unit describes each class whose inspect is the default ivar
 * walk by a row (src/codegen.c, emit_inspect_class_row): the ivars' names as
 * places in a string pool, their fields' offsets, nil bytes, how each one is
 * told set and how it renders. The rows, the pool and the rendering
 * function of each kind stay in the unit, which hands them to the walk in
 * an sp_insp_unit; the walk itself is generic and compiled once
 * (lib/sp_poly_cold.c). */
typedef struct { int name, arg; unsigned short off; short nb, setoff; unsigned char set : 4, obj : 2; } sp_insp_iv;
typedef struct { const char *name; unsigned short niv; unsigned char any1, ranked, computed;
  const sp_insp_iv *ivs; int (*order)(void *, int *); } sp_insp_cls;
/* What renders a row's value is named here only where one of the unit's rows
   needs it, so a program with none links none of it: an object's inspect,
   an Array of objects', and the names a computed instance_variable_set
   adds. */
typedef struct {
  const char *pool;                                     /* the ivars' names */
  const char *(*const *fn)(void *, const uint8_t *);    /* by kind; NULL with none */
  const char *(*anon_name)(int cls_id, void *p);        /* a row with no name's */
  const char *(*obj)(sp_RbVal);                         /* sp_poly_inspect */
  const char *(*oarr)(sp_PtrArray *, int);              /* sp_ObjPtrArray_inspect */
  void (*bivar_at)(struct sp_String_s *, const void *, sp_int, int);    /* sp_bivar_inspect_at */
  void (*bivar_into)(struct sp_String_s *, const void *, int, sp_int);  /* sp_bivar_inspect_into */
  int priv;   /* a name the compiler keeps to itself is in the pool: skip it */
} sp_insp_unit;
/* How a row is told set (its `set`): the numbers codegen's MSET_* write */
#define SP_INSP_SET_FLAG    1   /* its _sp_set_ flag */
#define SP_INSP_SET_UMARK   2   /* a box whose cls_id is not the unset mark */
#define SP_INSP_SET_NB      3   /* its nil byte clear */
#define SP_INSP_SET_POLY    4   /* a box that is not nil */
#define SP_INSP_SET_NONNULL 5   /* a pointer that is not NULL */
#define SP_INSP_SET_BOOL    6   /* a Boolean that is true */
#define SP_INSP_UNSET_MARK  0x5e70   /* codegen's SP_IVAR_UNSET_MARK */
#define SP_INSP_PRIVATE_MARK 0x7f    /* compiler.h's SP_IVAR_PRIVATE_MARK */
int sp_insp_set(const sp_insp_iv *v, const char *o);
/* #<Name:0xADDR @a=1, @b="x"> for the object p of class cls_id by its row d,
   or #<Name:0xADDR ...> for one the walk is already inside of */
const char *sp_insp_walk_row(const sp_insp_unit *u, const sp_insp_cls *d, int cls_id, void *p);
/* The object inspect switch's default arm: the walk of p by the row the
   unit's table tab, of n entries, has for cls_id, boxed as a new String;
   "#<Object>" for a class with no row */
sp_RbVal sp_insp_walk_box(const sp_insp_unit *u, const sp_insp_cls *const *tab, int n, int cls_id, void *p);
/* The renderers of the kinds that need nothing of the program's
   (lib/sp_poly_cold.c): s is the ivar's field, nb its nil byte or NULL (an
   Integer's or a Float's). A unit names one in its sp_insp_unit's fn. */
#define SP_INSP_KIND(name) const char *name(void *s, const uint8_t *nb)
SP_INSP_KIND(sp_insp_int);
SP_INSP_KIND(sp_insp_float);
SP_INSP_KIND(sp_insp_str);
SP_INSP_KIND(sp_insp_sym);
SP_INSP_KIND(sp_insp_bool);
SP_INSP_KIND(sp_insp_nil);
SP_INSP_KIND(sp_insp_poly);
SP_INSP_KIND(sp_insp_bigint);
SP_INSP_KIND(sp_insp_rational);
SP_INSP_KIND(sp_insp_time);
SP_INSP_KIND(sp_insp_regex);
SP_INSP_KIND(sp_insp_ints);
SP_INSP_KIND(sp_insp_floats);
SP_INSP_KIND(sp_insp_strs);
SP_INSP_KIND(sp_insp_polys);
SP_INSP_KIND(sp_insp_int_rows);
SP_INSP_KIND(sp_insp_float_rows);
SP_INSP_KIND(sp_insp_str_rows);
SP_INSP_KIND(sp_insp_str_int);
SP_INSP_KIND(sp_insp_str_str);
SP_INSP_KIND(sp_insp_int_int);
SP_INSP_KIND(sp_insp_int_str);
SP_INSP_KIND(sp_insp_sym_poly);
SP_INSP_KIND(sp_insp_str_poly);
SP_INSP_KIND(sp_insp_poly_poly);
SP_INSP_KIND(sp_insp_opaque);   /* a kind with no inspect of its own here */

/* ---- the walk guard: an object already on the path stops the walk ----
 *
 * `a = []; a << a` is legal Ruby, and so is a Struct that holds itself. Every
 * walk that descends into a container -- #inspect, ==, eql?, <=>, #hash,
 * #flatten, #join, puts -- would follow such a cycle until the C stack ran
 * out. CRuby's rb_exec_recursive keeps, per thread, the set of objects (or
 * object PAIRS) the current walk is already inside and answers a fixed result
 * for one it meets again; this is that set, as a small stack.
 *
 * Frames hold raw pointers that are only ever COMPARED, never dereferenced:
 * the collector does not move objects, and pushing a frame allocates nothing,
 * so a walk cannot collect the very object it is remembering. Per-worker
 * (SP_TLS) like the exception stack, and carried across a green thread's
 * suspension by sp_exc_ctx_save/load, so two fibers walking at once each keep
 * their own path. */
#define SP_POLY_RECUR_INSPECT 1
#define SP_POLY_RECUR_EQ      2   /* shared by ==, eql? and <=>: all three answer
                                     "equal" for a pair they are already inside */
#define SP_POLY_RECUR_HASH    3
#define SP_POLY_RECUR_FLATTEN 4
#define SP_POLY_RECUR_JOIN    5
#define SP_POLY_RECUR_PUTS    6   /* `puts a` walks an array without inspecting it */
/* What a repeated object contributes to a #hash: a fixed ODD constant, because
   nil, false and 0 all hash to 0 and a Struct holding itself must not hash like
   one holding nil. */
#define SP_POLY_RECUR_HASH_VALUE ((sp_int)0x3f5b9d7e2c1a4d05LL)
typedef struct sp_poly_recur_frame { const void *a, *b; int kind; int b_tag; sp_int hash_next; } sp_poly_recur_frame;
/* How many times a #hash walk has met a container it was already inside
   (sp_rbval_hash_member compares it before and after a member). It only
   counts up, per worker. */
extern SP_TLS unsigned sp_poly_recur_hash_cycles;
/* The frames grow on demand rather than sitting in a fixed TLS array: a fixed
   cap would leave a cycle whose repeated object is deeper than the cap running
   off the C stack, and kilobytes of TLS shift the layout (and the cost) of
   every hot per-worker variable -- the break stack's own comment records
   measuring 8% of optcarrot on exactly that. Only the pointer and the two
   counts live in TLS; the frames are malloc'd on the first push, doubled when
   full, and never shrunk, per worker. */
#ifndef SP_TLS_GROUP
extern SP_TLS sp_poly_recur_frame *sp_poly_recur_stack;
extern SP_TLS int sp_poly_recur_top;
#endif
extern SP_TLS int sp_poly_recur_cap;
void sp_poly_recur_grow(int want);   /* first allocation and every doubling */
/* A lookup scans the path: a real program's path is under ten frames, and a
   scan of that beats any table. But a scan at every level of a deep walk is
   quadratic -- a 2000-deep nest would compare 2000 frames at each of its 2000
   levels, where CRuby's rb_exec_recursive, a hash, stays linear. So past
   SP_POLY_RECUR_SCAN frames the path is also indexed (sp_inspect.c) and a
   lookup is one probe. Frames [0, sp_poly_recur_ixtop) are in the index; a pop
   below that simply lowers it, and the next deep push indexes what is missing. */
#define SP_POLY_RECUR_SCAN 32
extern SP_TLS int sp_poly_recur_ixtop;
int  sp_poly_recur_seen_deep(int kind, const void *a, const void *b);
int  sp_poly_recur_seen_deep_tagged(int kind, const void *a, const void *b, int b_tag);
void sp_poly_recur_index(void);      /* bring the index up to sp_poly_recur_top */
/* Is (kind, a, b, b_tag) already on the path? `b` is NULL for single-object
   kinds (inspect, hash, flatten, join, puts) and the other side of the pair
   for equality. An empty path reads one int and returns. */
static inline int sp_poly_recur_seen_tagged(int kind, const void *a, const void *b, int b_tag) {
  int top = sp_poly_recur_top;
  /* the scan covers SCAN frames; the push of the frame at index SCAN is the
     one that indexes (below), and from then on top is SCAN + 1 or more */
  if (SP_UNLIKELY(top > SP_POLY_RECUR_SCAN)) return sp_poly_recur_seen_deep_tagged(kind, a, b, b_tag);
  for (int i = top - 1; i >= 0; i--) {
    if (sp_poly_recur_stack[i].a == a && sp_poly_recur_stack[i].b == b &&
        sp_poly_recur_stack[i].b_tag == b_tag && sp_poly_recur_stack[i].kind == kind) return 1;
  }
  return 0;
}
static inline int sp_poly_recur_seen(int kind, const void *a, const void *b) {
  return sp_poly_recur_seen_tagged(kind, a, b, SP_TAG_OBJ);
}
/* Push a frame and return the mark to pass back to sp_poly_recur_pop. */
static inline int sp_poly_recur_push_tagged(int kind, const void *a, const void *b, int b_tag) {
  int mark = sp_poly_recur_top;
  if (SP_UNLIKELY(mark == sp_poly_recur_cap)) sp_poly_recur_grow(mark + 1);
  sp_poly_recur_stack[mark].a = a;
  sp_poly_recur_stack[mark].b = b;
  sp_poly_recur_stack[mark].kind = kind;
  sp_poly_recur_stack[mark].b_tag = b_tag;
  sp_poly_recur_stack[mark].hash_next = 0;
  sp_poly_recur_top = mark + 1;
  if (SP_UNLIKELY(mark >= SP_POLY_RECUR_SCAN)) sp_poly_recur_index();
  return mark;
}
static inline int sp_poly_recur_push(int kind, const void *a, const void *b) {
  return sp_poly_recur_push_tagged(kind, a, b, SP_TAG_OBJ);
}
static inline const void *sp_poly_recur_val_bits(sp_RbVal b) {
  if (b.tag == SP_TAG_NIL) return NULL;
  if (b.tag == SP_TAG_BOOL) return (const void *)(uintptr_t)(b.v.b ? 1 : 0);
  if (b.tag == SP_TAG_FLT) {
    uint64_t fbits = 0;
    SP_FLT_BITS(fbits, b.v.f);
    return (const void *)(uintptr_t)fbits;
  }
  uintptr_t bits = 0;
  memcpy(&bits, &b.v, sizeof(bits));
  return (const void *)bits;
}
static inline int sp_poly_recur_val_tag(sp_RbVal b) {
  return b.tag == SP_TAG_CLASS && b.cls_id == SP_CLASS_BY_NAME ? -SP_TAG_CLASS : b.tag;
}
static inline int sp_poly_recur_seen_val(int kind, const void *a, sp_RbVal b) {
  return sp_poly_recur_seen_tagged(kind, a, sp_poly_recur_val_bits(b), sp_poly_recur_val_tag(b));
}
static inline int sp_poly_recur_push_val(int kind, const void *a, sp_RbVal b) {
  return sp_poly_recur_push_tagged(kind, a, sp_poly_recur_val_bits(b), sp_poly_recur_val_tag(b));
}
static inline int sp_poly_recur_mark_val(int kind, const void *a, sp_RbVal b) {
  const void *kb = sp_poly_recur_val_bits(b);
  int bt = sp_poly_recur_val_tag(b);
  if (!sp_poly_recur_seen_tagged(kind, a, kb, bt)) return 0;
  for (int i = sp_poly_recur_top - 1; i >= 0; i--) {
    if (sp_poly_recur_stack[i].kind == kind && sp_poly_recur_stack[i].a == a &&
        sp_poly_recur_stack[i].b == kb && sp_poly_recur_stack[i].b_tag == bt) {
      sp_poly_recur_stack[i].hash_next = 1;
      break;
    }
  }
  return 1;
}
static inline void sp_poly_recur_pop(int mark) {
  sp_poly_recur_top = mark;
  if (SP_UNLIKELY(sp_poly_recur_ixtop > mark)) sp_poly_recur_ixtop = mark;
}
/* The current depth as a mark, for a walk that took a branch where it did not
   push: the pop that pairs with it then leaves the path exactly as it was. */
static inline int sp_poly_recur_save(void) { return sp_poly_recur_top; }
/* Drop every frame of `kind` from the top of the path. A walk about to raise
   with no answer to give -- an unlimited flatten or a join that met itself --
   takes its own frames with it, so nothing is left on the path for a later
   walk to trip over even where no handler restores the depth (an at_exit
   block still walks). A handler further out that does restore re-exposes the
   frames of walks that are still running, which is what it should do. */
static inline void sp_poly_recur_drop_kind(int kind) {
  int top = sp_poly_recur_top;
  while (top > 0 && sp_poly_recur_stack[top - 1].kind == kind) top--;
  sp_poly_recur_pop(top);
}
/* The Set package (packages/set/set.rb) walks its elements in Ruby, so its
   #inspect, #== and #flatten bind these through native_func and keep their
   frames on this same path: per fiber, restored by every longjmp, and with no
   `ensure` in the Ruby. `enter` answers the mark for sp_poly_recur_leave, or
   -1 when the walk is already inside that Set (or pair), which is the caller's
   cue to stop. The module is reachable by name from Ruby, so `leave` ignores a
   mark this path never handed out to a Set walk. The kinds are Set's own so a
   frame the runtime pushed for the same object or pair -- sp_poly_eql on two
   Sets reaches Set#== through the user hook -- is not mistaken for the Set
   walk's. */
/* Comparable#== on a pair (sp_poly_cmp_eq): CRuby's cmp_equal runs `<=>`
   under rb_exec_recursive_paired_outer, so a `<=>` that asks `==` of the
   same pair again unwinds to the outermost one, which answers false. The
   frame's hash_next holds that call's catch tag. The outermost is found by
   its kind, so no other walk has this number (SP_POLY_RECUR_BCMP_PAIR had). */
#define SP_POLY_RECUR_CMP_EQ      22
#define SP_POLY_RECUR_SET_INSPECT 7
#define SP_POLY_RECUR_SET_EQ      8
#define SP_POLY_RECUR_SET_FLATTEN 9
#define SP_POLY_RECUR_SET_HASH    10
/* warn(uplevel:)'s frames (sp_upl_call, lib/sp_poly_cold.c): never looked
   up, only walked */
#define SP_POLY_RECUR_UPL_CALL    11
#define SP_POLY_RECUR_UPL_FRAME   12
/* a Hash an each / select! loop is walking (sp_hash_iter_check_add,
   lib/sp_hash.h): a new key stored into it raises before it is stored */
#define SP_POLY_RECUR_HASH_ITER   13
/* a reopened builtin operator hook (Time, Range, MatchData) in flight:
   stored on the unwind-restored walk stack so a raise, throw, break or
   non-local return restores it automatically */
#define SP_POLY_RECUR_BHOOK       14
#define SP_POLY_RECUR_FROZEN      15
/* a pair of Hashes or Arrays a reopened <=> is comparing (sp_poly_cmp): the
   same pair met again inside it -- its builtin fallback before the def --
   compares as the builtin, while another pair still asks the method */
#define SP_POLY_RECUR_BCMP_PAIR   16
/* two Structs or Datas that Fluxpinel's walker compares (fluxpinel/src/struct.c):
   sp_poly_eq_deep pushes its own frame for the pair before it sends ==, so
   the walker's is another kind */
#define SP_POLY_RECUR_REC_EQ      17
/* two Structs or Datas that super in their class's own == compares: the
   frame of the call to that == is of the same pair, so this is another kind */
#define SP_POLY_RECUR_SUPER_EQ    18
/* and in its own eql?: an eql? asked inside an == of the pair is a walk of its own */
#define SP_POLY_RECUR_SUPER_EQL   19
#define SP_POLY_RECUR_TIME_EQ     20
/* a String whose order an object's own <=> is asked for (sp_poly_invcmp): one
   that asks the String back is answered nil */
#define SP_POLY_RECUR_INVCMP      21
static inline const void *sp_bhook_cls_key(int cls_id) {
  return (const void *)(uintptr_t)((unsigned)cls_id << 4);
}
static inline const void *sp_bhook_op_key(const char *op) {
  if (!op || !op[0]) return NULL;
  uintptr_t k = (unsigned char)op[0];
  if (op[1]) {
    k |= (uintptr_t)(unsigned char)op[1] << 8;
    if (op[2]) k |= (uintptr_t)(unsigned char)op[2] << 16;
  }
  return (const void *)(k << 4);
}
sp_int sp_poly_recur_enter_inspect(sp_RbVal set);
sp_int sp_poly_recur_enter_eq(sp_RbVal set, sp_RbVal other);
sp_int sp_poly_recur_enter_flatten(sp_RbVal set);
sp_int sp_poly_recur_enter_hash(sp_RbVal set);
void   sp_poly_recur_leave(sp_int mark);
#endif /* SP_INSPECT_H */
