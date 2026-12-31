#ifndef SP_MARSHAL_H
#define SP_MARSHAL_H
/* Marshal.dump / Marshal.load -- public interface to lib/sp_marshal.c.

   The serializer is a standalone translation unit. The read side (length / array
   element / hash pair / kind / symbol name) reuses the generic sp_json_* hooks
   in sp_gc.h. The construction side (intern a symbol, build a result array/hash,
   box Complex/Rational, dispatch a user object, raise) needs types and state
   that live only in the generated TU, so the generated TU fills the sp_marshal_v
   vtable below at startup (see sp_tu_init in codegen).

   Covers nil/true/false/Integer/Float/String/Symbol + Array + Hash + Bignum +
   Complex + Rational + plain user objects in the CRuby 4.8 wire format, with the
   object-link table so cyclic / shared references round-trip. */
#include "sp_gc.h"   /* sp_RbVal, sp_sym, sp_int, sp_float */

/* Object-link and symbol-link open-addressed hash table slots (internal to
   lib/sp_marshal.c). */
typedef struct {
  void *ptr;        /* NULL = empty slot (identity-less records only bump link_next) */
  int id;
} sp_mar_link;

typedef struct {
  size_t off;       /* byte offset into sp_mar_buf.sym_pool */
  size_t len;       /* byte length (supports embedded NULs) */
  uint32_t hash;    /* cached FNV-1a hash */
  int id_plus1;     /* 0 = empty slot, else symbol index + 1 */
} sp_mar_wsym;

/* Dump buffer + wire-emit primitives. Public so the codegen-generated
   per-class object dumper (registered as sp_marshal_v.obj_dump) can write the
   `o` form through them. */
typedef struct sp_mar_buf_s {
  char *p; size_t len, cap;
  /* object-link table: power-of-2 open-addressed pointer -> link id map,
     plus the next link id. */
  sp_mar_link *links; size_t nl, cl; int link_next;
  /* symbol-link table: every symbol is written in full once; a repeat emits
     `;<index>` (indices count symbols only, separate from object links). */
  sp_mar_wsym *wsyms; size_t nws, cws;
  char *sym_pool; size_t sym_pool_len, sym_pool_cap;
  int e_sym_id_plus1;  /* cached symbol-link id + 1 for "E" (0 = not yet written) */
  /* the values written so far, kept until the dump ends: the link table knows
     an object by its address, which a freed one would pass on */
  sp_RbVal *kept; size_t nk, ck;
  sp_RbVal kept0[6];           /* the first of them: a small dump allocates no more */
  struct sp_mar_buf_s *prev;   /* the writers at work (sp_marshal_mark_active) */
  sp_int left;   /* the levels Marshal.dump's limit still allows; negative: no limit */
} sp_mar_buf;
void sp_mar_b(sp_mar_buf *b, unsigned char c);
void sp_mar_sym(sp_mar_buf *b, const char *name);
void sp_mar_long(sp_mar_buf *b, long n);
void sp_mar_w(sp_mar_buf *b, sp_RbVal v);
/* gives ptr, not yet written, the next link id */
void sp_mar_remember(sp_mar_buf *b, void *ptr);
/* An Array's or Hash's own record (`[` or `{`), its link already taken: the
   body of a builtin subclass instance's `C` record (#7449). */
void sp_mar_w_body(sp_mar_buf *b, sp_RbVal v);
void sp_mar_w_bsub(sp_mar_buf *b, const char *nm, sp_RbVal v, long niv);
/* ...and its record's end after those ivars: a Time subclass instance's
   Time ivars and its link id; nothing for any other builtin. */
void sp_mar_w_bsub_end(sp_mar_buf *b, sp_RbVal v);
/* An exception's `o` record up to its own ivars: the class, `nivar` + 2, its
   message and its backtrace (an sp_Exception or a subclass laid out like one). */
void sp_mar_w_exc_head(sp_mar_buf *b, const char *cls, void *p, long nivar);
/* A _dump's record: `u`, the class and the String's bytes, under `I` with
   its encoding beside it unless the String is binary; TypeError for an
   answer that is no String. The caller has taken the object's link. */
void sp_mar_w_userdef(sp_mar_buf *b, const char *cls, sp_RbVal str);
/* Object p's link id, for one written with none yet: an instance of a Time
   subclass, which takes it after its own `u` record, ahead of a `U`'s data. */
void sp_mar_w_link(sp_mar_buf *b, void *p);

/* What obj_load's *ok says going in: iv has the instance variables that a
   Struct keeps beside its members */
enum { SP_MAR_BESIDE = 2 };
/* Runtime vtable filled by the generated TU (sp_tu_init). The read side uses
   the sp_json_* hooks in sp_gc.h instead. */
typedef struct {
  sp_sym  (*sym_intern)(const char *);
  sp_RbVal (*arr_new)(void);
  void     (*arr_push)(sp_RbVal arr, sp_RbVal v);
  sp_RbVal (*hash_new)(void);
  void     (*hash_set)(sp_RbVal h, sp_RbVal k, sp_RbVal v);
  sp_RbVal (*box_complex)(sp_RbVal re, sp_RbVal im);   /* the parts as loaded: Integers, Floats or Rationals */
  sp_RbVal (*box_rational)(sp_int num, sp_int den);
  int      (*obj_dump)(sp_mar_buf *b, int cls_id, void *p);   /* generated; writes `o` */
  /* into nil: a new object of the class; into an object: its ivars set
     from iv (a boxed PolyArray of name, value pairs). *ok says whether the
     class is known (and see SP_MAR_BESIDE) */
  sp_RbVal (*obj_load)(const char *clsname, sp_RbVal into, sp_RbVal iv, int *ok);
  /* custom marshal_load (U): into nil allocates an instance and verifies
     marshal_load exists; into an instance invokes its marshal_load(data) */
  sp_RbVal (*user_load)(const char *clsname, sp_RbVal into, sp_RbVal data);
  void     (*raise)(const char *cls, const char *msg);
  sp_RbVal (*hash_default)(sp_RbVal h, int *has_proc);    /* nil for none */
  void     (*hash_set_default)(sp_RbVal h, sp_RbVal d);   /* on a hash_new one */
  void     (*any_push)(sp_RbVal arr, sp_RbVal v);   /* push into a boxed Array of any kind */
  /* set by a host that loads a Struct or Data (`S`): obj_load then gets the
     member names, unprefixed, in iv */
  int      records;
  /* a class or module value's name, *module set for a module; NULL for an
     anonymous one, with *shown its #<Class:0x...>. And the class or module
     a name names, 0 for none */
  const char *(*cls_name)(sp_RbVal cls, int *module, const char **shown);
  int      (*cls_of_name)(const char *name, sp_RbVal *cls, int *module);
  /* set by a host whose obj_dump writes an exception (SP_BUILTIN_EXCEPTION)
     with its ivars, or returns 0 to leave it to the runtime */
  int      exceptions;
  int      (*hash_kwflagged)(sp_RbVal h);                /* ruby2_keywords_hash?; the :K ivar */
  void     (*hash_kwflag)(sp_RbVal h);
  /* a `u` record of a class of the program's with a _load: whether the
     class named has one, and the object it answers for the String */
  int      (*userdef_has)(const char *clsname);
  sp_RbVal (*userdef_load)(const char *clsname, sp_RbVal str);
  /* a Regexp or a bare Object.new / BasicObject.new: its whole record; the Regexp of a record's source and
     options (encoded: the record had an encoding ivar around it); a new bare object of that name (nil for
     another name), and its ivars set from iv as obj_load's */
  void     (*plain_dump)(sp_mar_buf *b, sp_RbVal v);
  sp_RbVal (*regexp_new)(const char *src, sp_int len, int opts, int encoded);
  sp_RbVal (*plain_new)(const char *clsname);
  void     (*plain_set)(sp_RbVal o, sp_RbVal iv);
  /* set by a program that requires socket: Addrinfo's marshal_dump, and the
     Addrinfo of what it answers */
  sp_RbVal (*addrinfo_dump)(sp_RbVal v);
  sp_RbVal (*addrinfo_load)(sp_RbVal data);
} sp_marshal_vt;
extern sp_marshal_vt sp_marshal_v;

/* the record of a Regexp of encoding kind `enc` (sp_re_encoding_kind), and the head of a bare object's */
void sp_mar_w_regexp(sp_mar_buf *b, const char *src, size_t len, int opts, int enc);
void sp_mar_w_plain_head(sp_mar_buf *b, const char *cls, long nivar);
void sp_marv_plain_dump(sp_mar_buf *b, sp_RbVal v);
sp_RbVal sp_marv_regexp_new(const char *src, sp_int len, int opts, int encoded);
sp_RbVal sp_marv_plain_new(const char *clsname);
void sp_marv_plain_set(sp_RbVal o, sp_RbVal iv);
const char *sp_marshal_dump(sp_RbVal v);
/* Marshal.dump(v, limit): limit an Integer, or anything else for none */
const char *sp_marshal_dump_limit(sp_RbVal v, sp_RbVal limit);
sp_RbVal sp_marshal_load(const char *s, sp_int len);
/* the same, with a call for each value once its record is read, whose
   answer takes the value's place in what holds it. link: the value is an
   `@` link to an object read before. Else *obj is the value, and what the
   call leaves there is what a later link answers. */
typedef sp_RbVal (*sp_mar_each_fn)(void *ctx, sp_RbVal v, int link, sp_RbVal *obj);
sp_RbVal sp_marshal_load_each(const char *s, sp_int len, sp_mar_each_fn each, void *ctx);
/* one value read from a stream, whose bytes after it are left there. fill puts the next n bytes of io in out and
   answers how many there were; each may be NULL. */
typedef sp_int (*sp_mar_fill_fn)(void *io, char *out, sp_int n);
sp_RbVal sp_marshal_load_io(void *io, sp_mar_fill_fn fill, sp_mar_each_fn each, void *ctx);
/* the typed copy this load already made of loaded container v for ivar kind `kind`, or NULL */
void *sp_mar_memo_get(sp_RbVal v, int kind);
/* records dst as that copy, which bx boxes (from the address of a slot that
   holds it), and answers it */
typedef sp_RbVal (*sp_mar_boxfn)(void *, const uint8_t *);
void *sp_mar_memo_put(sp_RbVal v, int kind, sp_mar_boxfn bx, void *dst);
void sp_marshal_mark_active(void);   /* mark the tables of the loads and dumps at work (lib/sp_marshal.c) */
#endif /* SP_MARSHAL_H */
