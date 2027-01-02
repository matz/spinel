#ifndef SP_CEXT_H
#define SP_CEXT_H
#include <ruby.h>
#include "sp_gc.h"
#include "sp_alloc.h"
#include "sp_proc.h"
sp_RbVal sp_cext_backtrace(void);
sp_RbVal sp_cext_object_class(sp_RbVal);
VALUE sp_cext_range_field(sp_RbVal, int);
int sp_cext_frozen(sp_RbVal);
int sp_cext_super_error(VALUE);
VALUE sp_cext_no_method_error(void);
int sp_cext_range_values(sp_RbVal, VALUE *, VALUE *, int *);
sp_RbVal sp_cext_hash_new(void);
sp_int sp_cext_hash_len(sp_RbVal);
void sp_hash_transform_remove(sp_RbVal, sp_RbVal);
int sp_cext_hash_step(sp_RbVal, int, sp_RbVal *, sp_RbVal *);
int sp_cext_hash_find(sp_RbVal, sp_RbVal, sp_RbVal *);
sp_RbVal sp_cext_hash_fetch(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_hash_delete(sp_RbVal, sp_RbVal);
void sp_cext_hash_empty(sp_RbVal);
sp_RbVal sp_cext_hash_copy(sp_RbVal);
sp_RbVal sp_cext_plain_object_new(void);
void sp_cext_hash_check_write(sp_RbVal);
void sp_cext_hash_set(sp_RbVal, sp_RbVal, sp_RbVal);
void sp_cext_hash_set_default(sp_RbVal, sp_RbVal);
sp_int sp_cext_object_to_int(sp_RbVal);
sp_RbVal sp_cext_integer_part(sp_RbVal);
sp_RbVal sp_cext_double_to_integer(double);
/* How NUM2LONG and its kin convert a Rational and a Complex: by the builtin's to_int, by the program's own, sent through
   its stub, not at all where the program undefines it (a TypeError), or, where the compiler cannot send the program's, with
   a NotImplementedError. The generated setup sets it. */
enum { SP_CEXT_TO_INT_BUILTIN, SP_CEXT_TO_INT_SENT, SP_CEXT_TO_INT_NONE, SP_CEXT_TO_INT_REFUSED };
extern int sp_cext_rational_to_int, sp_cext_complex_to_int;
int sp_cext_type(sp_RbVal, int (*)(int));
int sp_cext_hash_has_default_proc(sp_RbVal);
sp_RbVal sp_cext_hash_get(sp_RbVal, sp_RbVal);
int sp_cext_hidden_defined(sp_RbVal, sp_sym);
sp_RbVal sp_cext_hidden_get(sp_RbVal, sp_sym);
void sp_cext_hidden_set(sp_RbVal, sp_sym, sp_RbVal);
sp_RbVal sp_cext_freeze(sp_RbVal);
sp_RbVal sp_cext_ary_shift(sp_PolyArray *);
void sp_PolyArray_insert(sp_PolyArray *, sp_int, sp_RbVal);
sp_int sp_cext_ary_len(sp_RbVal);
sp_RbVal sp_cext_ary_get(sp_RbVal, sp_int);
sp_RbVal sp_cext_ary_delete(sp_RbVal, sp_RbVal, int *);
sp_RbVal sp_cext_ary_sort(sp_RbVal, int, int);
sp_RbVal sp_cext_ary_reverse(sp_RbVal);
sp_RbVal sp_PolyArray_delete_at(sp_PolyArray *, sp_int);
sp_RbVal sp_cext_rational(sp_RbVal, sp_RbVal);
void sp_cext_ary_store(sp_RbVal, long, sp_RbVal);
void sp_cext_ary_push(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_ary_pop(sp_RbVal);
double sp_cext_num2dbl(sp_RbVal);
sp_RbVal sp_cext_rational_num(sp_RbVal);
sp_RbVal sp_cext_rational_den(sp_RbVal);
sp_RbVal sp_cext_complex_real(sp_RbVal);
sp_RbVal sp_cext_complex_imag(sp_RbVal);
int sp_cext_integer_pack(sp_RbVal, void *, size_t, int);
const char *sp_cext_encoding_name(sp_RbVal);
sp_RbVal sp_cext_sym2str(sp_sym);
struct sp_String_s *sp_cext_sym_name_handle(sp_sym);
sp_RbVal sp_cext_intern_string(const char *);
sp_RbVal sp_cext_str_plus(sp_RbVal, sp_RbVal);
sp_RbVal sp_cext_widen_array(sp_RbVal);

/* Internal bridge. The compiler/recorder will use this only for opted-in
 * extensions; an ordinary generated translation unit never includes it. */
typedef struct {
    void (*init)(void);
    VALUE (**functions)(ANYARGS);
    size_t count;
    int initialized;
    VALUE *constants;
    size_t constant_count;
    const char *name;   /* the extension's name: its Class.new classes are named by it */
    const char *const *function_names, *const *constant_names;   /* as recorded; NULL for an allocator, or for the whole list where none was recorded */
    ID *method_ids;
    const int *supers;  /* per slot, the slot and arity rb_call_super reaches (-1: none); NULL when no method has one */
} sp_cext_extension;
void sp_cext_init(sp_cext_extension *);
void sp_cext_lock(void);
void sp_cext_unlock(void);
unsigned sp_cext_lock_depth(void);
unsigned sp_cext_lock_suspend(void);
void sp_cext_lock_resume(unsigned);
void sp_cext_lock_forked(void);   /* in a fork child: a new lock, held as the old one was */
int sp_cext_register_address(VALUE *);
int sp_cext_unwinding(void);
void sp_cext_resume_unwind(void);
/* the C method running now: its block, its name (rb_frame_this_func), and
   its extension, slot and receiver (rb_call_super) */
typedef struct { sp_Proc *block; ID method; sp_cext_extension *ext; int slot; VALUE self; } sp_cext_frame;
extern SP_TLS sp_cext_frame sp_cext_current_frame;
void sp_cext_yield_last(sp_Proc *, int);
extern SP_TLS VALUE sp_cext_errinfo;
/* The throw, break or return rb_protect stopped last, for rb_jump_tag; its value stays in the slot of its target. */
typedef struct { int kind, target, exc_top; void *home; } sp_cext_jump;
extern SP_TLS sp_cext_jump sp_cext_jumped;
void sp_cext_set_errinfo(VALUE);
/* Operation kinds: send, ivar read/write, constant read, literal eval. */
extern sp_RbVal (*sp_cext_dispatch_fn)(int, const char *, sp_RbVal, int, const sp_RbVal *, sp_Proc *);
sp_RbVal sp_cext_invoke(sp_cext_extension *, int, int, sp_RbVal, sp_PolyArray *, sp_Proc *);
void *sp_cext_allocate(sp_cext_extension *, int, int);
sp_RbVal sp_cext_duplicate(sp_RbVal, int);
extern sp_Class (*sp_cext_superclass_fn)(sp_Class);
extern sp_PolyArray *(*sp_cext_ancestors_fn)(sp_Class);
extern void *(*sp_cext_class_alloc_fn)(int);
const char *sp_cext_builtin_name(const char *);
extern sp_RbVal (*sp_cext_class_lookup_fn)(const char *);
extern const char *(*sp_cext_mod_name_fn)(sp_Class);
sp_RbVal sp_cext_class_lookup(const char *);
extern void *(*sp_cext_object_alloc_fn)(int);
extern int (*sp_cext_data_class_fn)(int);
extern sp_int (*sp_cext_builtin_id_fn)(const char *);
extern int (*sp_cext_package_data_fn)(int);
/* catch and throw over the generated unit's catch stack (rb_catch, rb_throw,
 * rb_iter_break) */
extern sp_RbVal (*sp_cext_catch_fn)(sp_RbVal, sp_RbVal (*)(void *), void *);
extern void (*sp_cext_throw_fn)(sp_RbVal, sp_RbVal);

VALUE sp_cext_value(sp_RbVal value);
sp_RbVal sp_cext_rbval(VALUE value);
sp_RbVal sp_cext_held_value(VALUE value);
VALUE sp_cext_small_bignum(sp_int n);
int sp_cext_handle_p(VALUE value);
typedef struct { size_t handles, depth; } sp_cext_arena_mark;
/* Restore depth but leave handles pinned for the enclosing C call. */
#define SP_CEXT_KEEP_PINS ((size_t)-1)
typedef struct { void *entries; size_t length, capacity, depth, calls; void *kept; sp_cext_frame frame; VALUE errinfo; sp_cext_jump jumped; } sp_cext_arena_context;
void sp_cext_arena_context_save(sp_cext_arena_context *);
void sp_cext_arena_context_load(const sp_cext_arena_context *);
void sp_cext_arena_context_dispose(sp_cext_arena_context *);
sp_cext_arena_mark sp_cext_arena_enter(void);
sp_cext_arena_mark sp_cext_arena_snapshot(void);
void sp_cext_arena_restore(sp_cext_arena_mark mark);
/* The handles a callback with foreign data saved, held for the call of C
   that owns the callback. */
typedef struct sp_cext_kept sp_cext_kept;
size_t sp_cext_call_enter(void);
void sp_cext_call_leave(size_t level);
sp_cext_kept *sp_cext_kept_current(void);
void sp_cext_kept_release(sp_cext_kept *kept);
int sp_cext_keep(sp_cext_kept *owner, sp_cext_arena_mark mark, int direct);
int sp_cext_keep_calls(sp_cext_arena_context *ctx, sp_cext_arena_mark mark);
void sp_cext_keep_strays(sp_cext_arena_mark mark);
size_t sp_cext_handle_count(void);
size_t sp_cext_handle_capacity(void);
void sp_cext_mark_roots(void);
void sp_cext_sweep_handles(int full);

/* Layout prefix for the compiler's future data classes. The compiler adds
 * Ruby ivars after this prefix and calls these helpers from its scan/finalize
 * functions. The standalone wrapper tests the same lifecycle today. */
typedef struct {
    sp_int cls_id;
    void *cext_data;
    const rb_data_type_t *cext_type;
} sp_cext_data;
void sp_cext_data_scan(void *object);
void sp_cext_data_finalize(void *object);
sp_cext_data *sp_cext_data_new(int cls_id, void *data, const rb_data_type_t *type);
int sp_cext_data_is_kind_of(const sp_cext_data *object, const rb_data_type_t *type);

void sp_cext_exceptions_init(void);
/* Installed by the future compiler bridge for exception classes carrying
 * Ruby ivars. It must allocate the complete generated struct and scan it. */
extern void (*sp_cext_warn_fn)(const char *);
extern sp_RbVal (*sp_cext_exception_new_fn)(const char *, const char *);


#endif
