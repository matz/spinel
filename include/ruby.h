/* Restricted source API for Spinel extensions. This is not the CRuby ABI. */
#ifndef SPINEL_RUBY_H
#define SPINEL_RUBY_H

/* What CRuby's ruby.h brings in for every extension, ahead of any system
   header as its config.h does: the GNU / Darwin feature macros, so a
   -std=c11 build still declares clock_gettime and getpid, and <time.h>,
   <unistd.h>, bool and rb_pid_t (sqlite3 keeps a struct timespec deadline
   and the pid that opened the database), and the C library headers it
   includes on every platform, so memcpy, calloc, snprintf, isspace, errno
   and va_list need no include of the extension's own (ed25519, lz4-ruby) */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif
#ifdef RUBY_EXTCONF_H
#include RUBY_EXTCONF_H
#endif
#include <stdint.h>
#include <inttypes.h>
#include <stddef.h>
#include <limits.h>
#include <stdbool.h>
#include <time.h>
#include <sys/time.h>
#include <sys/types.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#ifndef _WIN32
#include <unistd.h>
#include <strings.h>
#else
/* getpid, which CRuby's win32.h declares for an extension there (sqlite3
   compares the pid that opened a database with its own) */
#include <process.h>
#endif

#define HAVE_RUBY_DEFINES_H 1
#define HAVE_RUBY_ENCODING_H 1
#define HAVE_RUBY_IO_H 1
#define HAVE_RUBY_RE_H 1
#define HAVE_RUBY_ST_H 1
#define HAVE_RUBY_THREAD_H 1
#define HAVE_RUBY_UTIL_H 1
#define HAVE_RUBY_VERSION_H 1

#ifdef __cplusplus
extern "C" {
#endif

typedef uintptr_t VALUE;
typedef uintptr_t ID;
typedef intptr_t SIGNED_VALUE;
typedef pid_t rb_pid_t;

/* config.h feature checks used by extensions for C library headers and prototypes. */
#define HAVE_INTTYPES_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDBOOL_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_TIME_H 1
#define HAVE_PROTOTYPES 1
#define HAVE_STDARG_PROTOTYPES 1
#ifndef _WIN32
#define HAVE_FCNTL_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#endif

/* config.h's helper for a -D value an extension prints (racc's
   RACC_INFO_VERSION) */
#define STRINGIZE(expr) STRINGIZE0(expr)
#define STRINGIZE0(expr) #expr
#define PRI_SIZE_PREFIX "z"
#define PRIdSIZE PRI_SIZE_PREFIX "d"
#define PRIiSIZE PRI_SIZE_PREFIX "i"
#define PRIoSIZE PRI_SIZE_PREFIX "o"
#define PRIuSIZE PRI_SIZE_PREFIX "u"
#define PRIxSIZE PRI_SIZE_PREFIX "x"
#define PRIXSIZE PRI_SIZE_PREFIX "X"
#define PRI_PTRDIFF_PREFIX "t"
#define PRIdPTRDIFF PRI_PTRDIFF_PREFIX "d"
#define PRIiPTRDIFF PRI_PTRDIFF_PREFIX "i"
#define PRIoPTRDIFF PRI_PTRDIFF_PREFIX "o"
#define PRIuPTRDIFF PRI_PTRDIFF_PREFIX "u"
#define PRIxPTRDIFF PRI_PTRDIFF_PREFIX "x"
#define PRIXPTRDIFF PRI_PTRDIFF_PREFIX "X"
/* Widths for extension preprocessor tests, in bytes on the target. */
#define SIZEOF_SHORT __SIZEOF_SHORT__
#define SIZEOF_INT __SIZEOF_INT__
#define SIZEOF_LONG __SIZEOF_LONG__
#define SIZEOF_LONG_LONG __SIZEOF_LONG_LONG__
#define SIZEOF_FLOAT __SIZEOF_FLOAT__
#define SIZEOF_DOUBLE __SIZEOF_DOUBLE__
#define SIZEOF_VOIDP __SIZEOF_POINTER__
#define SIZEOF_VALUE __SIZEOF_POINTER__
#define SIZEOF_SIZE_T __SIZEOF_SIZE_T__
#define SIZEOF_PTRDIFF_T __SIZEOF_PTRDIFF_T__
#define SIZEOF_INTPTR_T __SIZEOF_POINTER__
#define SIZEOF_UINTPTR_T __SIZEOF_POINTER__
#define SIZEOF_INT8_T 1
#define SIZEOF_INT16_T 2
#define SIZEOF_INT32_T 4
#define SIZEOF_INT64_T 8
#define SIZEOF_UINT8_T 1
#define SIZEOF_UINT16_T 2
#define SIZEOF_UINT32_T 4
#define SIZEOF_UINT64_T 8
/* "%"PRIsVALUE in an rb_raise format takes a VALUE and prints its to_s, or
   its inspect with the + flag, as CRuby's does */
#define PRI_VALUE_PREFIX "l"
#define PRI_LL_PREFIX "ll"
#define RUBY_PRI_VALUE_MARK "\v"
#define PRIsVALUE PRIiPTR RUBY_PRI_VALUE_MARK

#define Qfalse ((VALUE)0x00)
#define Qnil   ((VALUE)0x08)
#define Qtrue  ((VALUE)0x14)
#define Qundef ((VALUE)0x34)
#define RUBY_Qfalse Qfalse
#define RUBY_Qnil Qnil
#define RUBY_Qtrue Qtrue
#define RUBY_Qundef Qundef
#define USE_FLONUM 0
#define RUBY_INTEGER_UNIFICATION 1
#define RUBY_FIXNUM_FLAG ((VALUE)1)
#define RUBY_SYMBOL_FLAG ((VALUE)0x0c)
#define RUBY_SPECIAL_SHIFT 8
#define RUBY_FIXNUM_MAX (INTPTR_MAX / 2)
#define RUBY_FIXNUM_MIN (INTPTR_MIN / 2)

#define FIXNUM_MIN RUBY_FIXNUM_MIN
#define FIXNUM_MAX RUBY_FIXNUM_MAX
/* The exclusive upper bound is exactly representable as a double. */
#define RB_POSFIXABLE(n) ((n) < (RUBY_FIXNUM_MAX + 1))
#define RB_NEGFIXABLE(n) ((n) >= RUBY_FIXNUM_MIN)
#define RB_FIXABLE(n) (RB_POSFIXABLE(n) && RB_NEGFIXABLE(n))
#define POSFIXABLE RB_POSFIXABLE
#define NEGFIXABLE RB_NEGFIXABLE
#define FIXABLE RB_FIXABLE

#define NIL_P(v) ((VALUE)(v) == Qnil)
#define RTEST(v) (((VALUE)(v) & ~(VALUE)Qnil) != Qfalse)
#define FIXNUM_P(v) (((VALUE)(v) & RUBY_FIXNUM_FLAG) != 0)
#define SYMBOL_P(v) (((VALUE)(v) & (VALUE)0xff) == RUBY_SYMBOL_FLAG)
static inline int sp_cext_flonum_p(VALUE v) { (void)v; return 0; }
static inline int sp_cext_special_const_p(VALUE v) {
    return FIXNUM_P(v) || SYMBOL_P(v) || v == Qfalse || v == Qnil || v == Qtrue || v == Qundef;
}
#define FLONUM_P(v) sp_cext_flonum_p((VALUE)(v))
#define SPECIAL_CONST_P(v) sp_cext_special_const_p((VALUE)(v))
#define RB_NIL_P NIL_P
#define RB_TEST RTEST
#define RB_FIXNUM_P FIXNUM_P
#define RB_SYMBOL_P SYMBOL_P
#define RB_FLONUM_P FLONUM_P
#define RB_SPECIAL_CONST_P SPECIAL_CONST_P

/* Unsigned shifting avoids undefined behaviour for negative integers. Decode
 * without an implementation-defined unsigned-to-signed conversion or shift. */
#define INT2FIX(n) (((VALUE)(SIGNED_VALUE)(n) << 1) | RUBY_FIXNUM_FLAG)
static inline SIGNED_VALUE sp_cext_fix2long(VALUE v) {
    VALUE magnitude = v >> 1;
    return (v & ((VALUE)1 << (sizeof(VALUE) * CHAR_BIT - 1)))
        ? -1 - (SIGNED_VALUE)(~magnitude & (VALUE)INTPTR_MAX)
        : (SIGNED_VALUE)magnitude;
}
#define LONG2FIX INT2FIX
#define FIX2LONG(v) sp_cext_fix2long((VALUE)(v))
#define RB_FIX2LONG FIX2LONG
#define FIX2INT(v) ((int)FIX2LONG(v))
#define RB_INT2FIX INT2FIX
#define RB_CHR2FIX(c) INT2FIX((unsigned char)(c))
#define CHR2FIX RB_CHR2FIX
#define FIX2ULONG(v) ((unsigned long)FIX2LONG(v))
VALUE rb_to_int(VALUE);
VALUE rb_check_to_int(VALUE);
int rb_num2int(VALUE);
VALUE rb_Integer(VALUE);
#define HAVE_LONG_LONG 1
#ifndef LONG_LONG
#define LONG_LONG long long
#endif
VALUE rb_ll2inum(long long);
VALUE rb_time_num_new(VALUE, VALUE);
VALUE rb_float_new(double);
#define NUM2INT(v) rb_num2int((VALUE)(v))
#define LL2NUM(v) rb_ll2inum((long long)(v))
long rb_num2long(VALUE);
#define NUM2LONG(v) rb_num2long((VALUE)(v))
#define INT2NUM(v) LL2NUM((int)(v))
#define LONG2NUM(v) LL2NUM((long)(v))
#define DBL2NUM(v) rb_float_new((double)(v))
long long rb_num2ll(VALUE);
#define NUM2LL(v) rb_num2ll((VALUE)(v))
unsigned long rb_num2ulong(VALUE);
#define NUM2ULONG(v) rb_num2ulong((VALUE)(v))
unsigned long long rb_num2ull(VALUE);
#define NUM2ULL(v) rb_num2ull((VALUE)(v))
#if SIZE_MAX == ULLONG_MAX
#define NUM2SIZET(v) ((size_t)NUM2ULL(v))
#else
#define NUM2SIZET(v) ((size_t)NUM2ULONG(v))
#endif
/* the narrower conversions take CRuby's ranges: a negative number down to the
   signed type's minimum wraps, past either end raises its RangeError */
unsigned int rb_num2uint(VALUE);
short rb_num2short(VALUE);
unsigned short rb_num2ushort(VALUE);
char rb_num2chr(VALUE);
#define NUM2UINT(v) rb_num2uint((VALUE)(v))
#define FIX2UINT(v) rb_num2uint((VALUE)(v))
#define NUM2SHORT(v) rb_num2short((VALUE)(v))
#define NUM2USHORT(v) rb_num2ushort((VALUE)(v))
#define NUM2CHR(v) rb_num2chr((VALUE)(v))
#define RB_NUM2CHR NUM2CHR
VALUE rb_ull2inum(unsigned long long);
VALUE rb_int2inum(intptr_t n);
VALUE rb_uint2inum(uintptr_t n);
#define rb_int_new rb_int2inum
#define rb_uint_new rb_uint2inum
VALUE rb_Rational(VALUE, VALUE);
#define rb_rational_new rb_Rational
#define rb_rational_new2(a, b) rb_rational_new((a), (b))
VALUE rb_complex_new(VALUE, VALUE);
#define ULL2NUM(v) rb_ull2inum((unsigned long long)(v))
#define ULONG2NUM(v) ULL2NUM((unsigned long)(v))
#define UINT2NUM(v) ULL2NUM((unsigned int)(v))
#define SIZET2NUM(v) ULL2NUM((size_t)(v))
/* The width and signedness of mode_t and dev_t vary by platform. */
#define SP_CEXT_NUM_TO(t, v) _Generic((t)0, \
    short: rb_num2short, unsigned short: rb_num2ushort, \
    int: rb_num2int, unsigned int: rb_num2uint, \
    long: rb_num2long, unsigned long: rb_num2ulong, \
    long long: rb_num2ll, unsigned long long: rb_num2ull)((VALUE)(v))
#define SP_CEXT_TO_NUM(t, v) _Generic((t)0, \
    unsigned short: rb_ull2inum, unsigned int: rb_ull2inum, \
    unsigned long: rb_ull2inum, unsigned long long: rb_ull2inum, \
    default: rb_ll2inum)((t)(v))
#define NUM2PIDT(v) SP_CEXT_NUM_TO(pid_t, v)
#define PIDT2NUM(v) SP_CEXT_TO_NUM(pid_t, v)
#define NUM2UIDT(v) SP_CEXT_NUM_TO(uid_t, v)
#define UIDT2NUM(v) SP_CEXT_TO_NUM(uid_t, v)
#define NUM2GIDT(v) SP_CEXT_NUM_TO(gid_t, v)
#define GIDT2NUM(v) SP_CEXT_TO_NUM(gid_t, v)
#define NUM2MODET(v) SP_CEXT_NUM_TO(mode_t, v)
#define MODET2NUM(v) SP_CEXT_TO_NUM(mode_t, v)
#define NUM2TIMET(v) SP_CEXT_NUM_TO(time_t, v)
#define TIMET2NUM(v) SP_CEXT_TO_NUM(time_t, v)
#define NUM2OFFT(v) SP_CEXT_NUM_TO(off_t, v)
#define OFFT2NUM(v) SP_CEXT_TO_NUM(off_t, v)
#define NUM2SSIZET(v) SP_CEXT_NUM_TO(ssize_t, v)
#define SSIZET2NUM(v) SP_CEXT_TO_NUM(ssize_t, v)
#define NUM2DEVT(v) SP_CEXT_NUM_TO(dev_t, v)
#define DEVT2NUM(v) SP_CEXT_TO_NUM(dev_t, v)
#define RB_INT2NUM INT2NUM
#define RB_UINT2NUM UINT2NUM
#define RB_LONG2NUM LONG2NUM
#define RB_NUM2LONG NUM2LONG
#define RB_NUM2INT NUM2INT
/* of a Bignum: its sign, the bytes of its magnitude with the leading zero bits of the top one, and its value,
   RangeError when the value does not fit */
int sp_cext_integer_sign(VALUE);
#define RBIGNUM_POSITIVE_P(v) (sp_cext_integer_sign((VALUE)(v)) >= 0)
size_t rb_absint_size(VALUE, int *);
size_t rb_absint_numwords(VALUE, size_t, size_t *);
long long rb_big2ll(VALUE);
unsigned long long rb_big2ull(VALUE);
VALUE rb_int2big(intptr_t);
VALUE rb_uint2big(uintptr_t);
VALUE rb_big_norm(VALUE);
VALUE rb_dbl2big(double);
VALUE rb_big2str(VALUE, int);
struct timespec rb_time_timespec(VALUE);
struct timespec rb_time_timespec_interval(VALUE);
struct timeval rb_time_timeval(VALUE);
struct timeval rb_time_interval(VALUE);

double rb_cstr_to_dbl(const char *, int);
double rb_str_to_dbl(VALUE, int);
double rb_num2dbl(VALUE);
VALUE rb_str_to_inum(VALUE, int, int);
VALUE rb_cstr_to_inum(const char *, int, int);
VALUE rb_cstr2inum(const char *, int);
VALUE rb_Float(VALUE);
double rb_big2dbl(VALUE);
double rb_float_value(VALUE);
#define RFLOAT_VALUE(v) rb_float_value((VALUE)(v))
#define NUM2DBL(v) rb_num2dbl((VALUE)(v))
VALUE rb_rational_num(VALUE);
VALUE rb_rational_den(VALUE);
VALUE rb_complex_real(VALUE);
VALUE rb_complex_imag(VALUE);
enum { INTEGER_PACK_MSWORD_FIRST = 0x01, INTEGER_PACK_LSWORD_FIRST = 0x02,
       INTEGER_PACK_MSBYTE_FIRST = 0x10, INTEGER_PACK_LSBYTE_FIRST = 0x20,
       INTEGER_PACK_NATIVE_BYTE_ORDER = 0x40, INTEGER_PACK_2COMP = 0x80,
       INTEGER_PACK_FORCE_BIGNUM = 0x100, INTEGER_PACK_NEGATIVE = 0x200,
       INTEGER_PACK_FORCE_GENERIC_IMPLEMENTATION = 0x400 };
#define INTEGER_PACK_BIG_ENDIAN (INTEGER_PACK_MSWORD_FIRST | INTEGER_PACK_MSBYTE_FIRST)
#define INTEGER_PACK_LITTLE_ENDIAN (INTEGER_PACK_LSWORD_FIRST | INTEGER_PACK_LSBYTE_FIRST)
VALUE rb_integer_unpack(const void *, size_t, size_t, size_t, int);
int rb_integer_pack(VALUE, void *, size_t, size_t, size_t, int);
#define ID2SYM(id) (((VALUE)(id) << RUBY_SPECIAL_SHIFT) | RUBY_SYMBOL_FLAG)
#ifdef SP_CEXT_RECORDER
/* Keep this ID-producing operation visible in preprocessed extension source. */
ID sp_cext_scanned_sym2id(VALUE);
#define SYM2ID(v) sp_cext_scanned_sym2id((v))
#else
#define SYM2ID(v) ((ID)((VALUE)(v) >> RUBY_SPECIAL_SHIFT))
#endif
#define RB_ID2SYM ID2SYM
#define RB_SYM2ID SYM2ID
#define RB_GC_GUARD(v) (v)
#if defined(__GNUC__) || defined(__clang__)
#define RB_LIKELY(x) __builtin_expect(!!(x), 1)
#define RB_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define RB_LIKELY(x) (x)
#define RB_UNLIKELY(x) (x)
#endif
#define RUBY_FUNC_EXPORTED
#define RUBY_EXTERN extern
#define InitVM(ext) do { void InitVM_##ext(void); InitVM_##ext(); } while (0)
void ruby_xfree(void *);
#define xfree ruby_xfree
void *ruby_xmalloc(size_t);
void *ruby_xmalloc2(size_t, size_t);
void *ruby_xcalloc(size_t, size_t);
void *ruby_xrealloc(void *, size_t);
void *ruby_xrealloc2(void *, size_t, size_t);
#define xmalloc ruby_xmalloc
#define xmalloc2 ruby_xmalloc2
#define xcalloc ruby_xcalloc
#define xrealloc ruby_xrealloc
#define xrealloc2 ruby_xrealloc2
#define ALLOC_N(type,n) ((type *)ruby_xmalloc2((size_t)(n),sizeof(type)))
#define ALLOC(type) ((type *)ruby_xmalloc(sizeof(type)))
#define ZALLOC_N(type,n) ((type *)ruby_xcalloc((size_t)(n),sizeof(type)))
#define ZALLOC(type) ZALLOC_N(type,1)
#define MEMZERO(p, type, n) memset((p), 0, sp_cext_memsize(sizeof(type), (n)))
#define MEMCMP(a, b, type, n) memcmp((a), (b), sp_cext_memsize(sizeof(type), (n)))
#define MEMCPY(to, from, type, n) memcpy((to), (from), sp_cext_memsize(sizeof(type), (n)))
#define MEMMOVE(to, from, type, n) memmove((to), (from), sp_cext_memsize(sizeof(type), (n)))
#define REALLOC_N(var,type,n) ((var)=(type *)ruby_xrealloc2((void *)(var),(size_t)(n),sizeof(type)))
#define RB_ALLOC_N ALLOC_N
#define RB_ALLOC ALLOC
#define RB_ZALLOC_N ZALLOC_N
#define RB_ZALLOC ZALLOC
#define RB_REALLOC_N REALLOC_N
void *rb_alloc_tmp_buffer(volatile VALUE *, long);
void *rb_alloc_tmp_buffer_with_count(volatile VALUE *, size_t, size_t);
void rb_free_tmp_buffer(volatile VALUE *);
void *sp_cext_allocv(volatile VALUE *, size_t, size_t);
#define RB_ALLOCV(handle,size) rb_alloc_tmp_buffer(&(handle),(long)(size))
#define RB_ALLOCV_END(handle) rb_free_tmp_buffer(&(handle))
#define RB_ALLOCV_N(type,handle,count) ((type *)sp_cext_allocv(&(handle),sizeof(type),(size_t)(count)))
#define ALLOCV RB_ALLOCV
#define ALLOCV_N RB_ALLOCV_N
#define ALLOCV_END RB_ALLOCV_END
/* CRuby's value_type.h numbers */
#define RUBY_T_MASK 0x1f
#define T_MASK RUBY_T_MASK
enum { T_NONE = 0x00, T_OBJECT = 0x01, T_CLASS = 0x02, T_MODULE = 0x03, T_FLOAT = 0x04,
       T_STRING = 0x05, T_REGEXP = 0x06, T_ARRAY = 0x07, T_HASH = 0x08, T_STRUCT = 0x09,
       T_BIGNUM = 0x0a, T_FILE = 0x0b, T_DATA = 0x0c, T_MATCH = 0x0d, T_COMPLEX = 0x0e,
       T_RATIONAL = 0x0f, T_NIL = 0x11, T_TRUE = 0x12, T_FALSE = 0x13, T_SYMBOL = 0x14,
       T_FIXNUM = 0x15, T_UNDEF = 0x16 };
#define RUBY_T_NONE T_NONE
#define RUBY_T_OBJECT T_OBJECT
#define RUBY_T_CLASS T_CLASS
#define RUBY_T_MODULE T_MODULE
#define RUBY_T_FLOAT T_FLOAT
#define RUBY_T_STRING T_STRING
#define RUBY_T_REGEXP T_REGEXP
#define RUBY_T_ARRAY T_ARRAY
#define RUBY_T_HASH T_HASH
#define RUBY_T_STRUCT T_STRUCT
#define RUBY_T_BIGNUM T_BIGNUM
#define RUBY_T_FILE T_FILE
#define RUBY_T_DATA T_DATA
#define RUBY_T_MATCH T_MATCH
#define RUBY_T_COMPLEX T_COMPLEX
#define RUBY_T_RATIONAL T_RATIONAL
#define RUBY_T_NIL T_NIL
#define RUBY_T_TRUE T_TRUE
#define RUBY_T_FALSE T_FALSE
#define RUBY_T_SYMBOL T_SYMBOL
#define RUBY_T_FIXNUM T_FIXNUM
#define RUBY_T_UNDEF T_UNDEF
int rb_type(VALUE);
#define TYPE(v) rb_type((VALUE)(v))
#define RB_BUILTIN_TYPE(v) rb_type((VALUE)(v))
#define BUILTIN_TYPE RB_BUILTIN_TYPE
#define RB_TYPE_P(v,t) (rb_type((VALUE)(v)) == (t))
#define RB_FLOAT_TYPE_P(v) RB_TYPE_P((v), T_FLOAT)
static inline int sp_cext_integer_type_p(VALUE v) { return FIXNUM_P(v) || RB_TYPE_P(v, T_BIGNUM); }
#define RB_INTEGER_TYPE_P sp_cext_integer_type_p
VALUE rb_obj_class(VALUE);
VALUE rb_obj_id(VALUE);
VALUE rb_class_real(VALUE);
const char *rb_class2name(VALUE);
VALUE rb_mod_name(VALUE klass);
VALUE rb_class_name(VALUE);
VALUE rb_class_path(VALUE);
void rb_check_type(VALUE, int);
#define Check_Type(value,type) rb_check_type((VALUE)(value),(type))
#define CLASS_OF(v) rb_obj_class((VALUE)(v))
VALUE rb_external_str_new(const char *, long);
VALUE rb_external_str_new_cstr(const char *);
VALUE rb_locale_str_new(const char *, long);
VALUE rb_locale_str_new_cstr(const char *);
VALUE rb_filesystem_str_new(const char *, long);
VALUE rb_filesystem_str_new_cstr(const char *);
VALUE rb_usascii_str_new(const char *, long);
VALUE rb_usascii_str_new_cstr(const char *);
#define rb_usascii_str_new2 rb_usascii_str_new_cstr
#define rb_usascii_str_new_static rb_usascii_str_new
VALUE rb_utf8_str_new(const char *, long);
VALUE rb_utf8_str_new_cstr(const char *);
VALUE rb_io_print(int, const VALUE *, VALUE);
VALUE rb_str_format(int, const VALUE *, VALUE);
VALUE rb_sprintf(const char *, ...);
VALUE rb_vsprintf(const char *, va_list);
VALUE rb_str_catf(VALUE, const char *, ...);
VALUE rb_str_vcatf(VALUE, const char *, va_list);
#define OBJ_FREEZE(v) rb_obj_freeze((VALUE)(v))
#define RB_OBJ_FREEZE OBJ_FREEZE
VALUE rb_obj_dup(VALUE);
VALUE rb_obj_clone(VALUE);
VALUE rb_obj_freeze(VALUE);
VALUE rb_obj_init_copy(VALUE, VALUE);
#define RB_OBJ_INIT_COPY(obj, orig) ((obj) != (orig) && (rb_obj_init_copy((obj), (orig)), 1))
#define OBJ_INIT_COPY(obj, orig) RB_OBJ_INIT_COPY(obj, orig)
VALUE rb_obj_frozen_p(VALUE);
#define OBJ_FROZEN(v) RTEST(rb_obj_frozen_p((VALUE)(v)))
#define RB_OBJ_FROZEN OBJ_FROZEN
#define RB_OBJ_FROZEN_RAW(v) OBJ_FROZEN(v)
/* the class of the value; a singleton class is not told apart */
#define rb_class_of(v) rb_obj_class((VALUE)(v))
const char *rb_obj_classname(VALUE);
VALUE rb_obj_is_instance_of(VALUE, VALUE);
VALUE rb_obj_is_proc(VALUE);
VALUE rb_obj_is_kind_of(VALUE, VALUE);
VALUE rb_class_superclass(VALUE);
VALUE rb_mod_ancestors(VALUE);
VALUE rb_class_inherited_p(VALUE, VALUE);
/* a literal name and length, as rb_intern2; the encoding is not kept */
#define rb_intern3(name, len, enc) ((void)(enc), rb_intern2(name, len))
VALUE rb_path_to_class(VALUE);
VALUE rb_path2class(const char *);
void rb_ext_ractor_safe(bool);
int rb_scan_args(int, const VALUE *, const char *, ...);
/* CRuby's reading of a Range over a sequence of `len`: Qfalse when the
   argument is no Range, Qnil when the Range is out of it (err 0) and Qtrue
   with its start and length otherwise */
VALUE rb_range_beg_len(VALUE, long *, long *, long, int);

void rb_gc_adjust_memory_usage(ssize_t);
int rb_during_gc(void);
void rb_gc_mark(VALUE);
void rb_gc_mark_locations(const VALUE *, const VALUE *);
void rb_gc_mark_maybe(VALUE);
void rb_gc_mark_movable(VALUE);
VALUE rb_gc_location(VALUE);
void rb_gc_register_address(VALUE *);
void rb_gc_unregister_address(VALUE *);
void rb_global_variable(VALUE *);
void rb_gc_register_mark_object(VALUE);
VALUE sp_cext_obj_write(VALUE, VALUE *, VALUE);
void sp_cext_obj_written(VALUE, VALUE);
#define RB_OBJ_WRITE(a, slot, b) sp_cext_obj_write((VALUE)(a), (VALUE *)(slot), (VALUE)(b))
#define RB_OBJ_WRITTEN(a, oldv, b) sp_cext_obj_written((VALUE)(a), (VALUE)(b))

typedef void (*RUBY_DATA_FUNC)(void *);
typedef struct rb_data_type_struct {
    const char *wrap_struct_name;
    struct {
        RUBY_DATA_FUNC dmark;
        RUBY_DATA_FUNC dfree;
        size_t (*dsize)(const void *);
        RUBY_DATA_FUNC dcompact;
        void *reserved[1];
    } function;
    const struct rb_data_type_struct *parent;
    void *data;
    VALUE flags;
} rb_data_type_t;
#define RUBY_DEFAULT_FREE ((RUBY_DATA_FUNC)-1)
#define RUBY_NEVER_FREE ((RUBY_DATA_FUNC)0)
#define RUBY_TYPED_DEFAULT_FREE RUBY_DEFAULT_FREE
#define RUBY_TYPED_NEVER_FREE RUBY_NEVER_FREE
#define RUBY_TYPED_FREE_IMMEDIATELY ((VALUE)1)
#define RUBY_TYPED_WB_PROTECTED ((VALUE)32)

VALUE rb_data_object_wrap(VALUE, void *, RUBY_DATA_FUNC, RUBY_DATA_FUNC);
VALUE rb_data_object_zalloc(VALUE, size_t, RUBY_DATA_FUNC, RUBY_DATA_FUNC);
#define Data_Wrap_Struct(k,m,f,p) rb_data_object_wrap((k),(p),(RUBY_DATA_FUNC)(m),(RUBY_DATA_FUNC)(f))
#define Data_Make_Struct(k,T,m,f,p) ({ VALUE _v=rb_data_object_zalloc((k),sizeof(T),(RUBY_DATA_FUNC)(m),(RUBY_DATA_FUNC)(f)); (p)=(T *)DATA_PTR(_v); _v; })
#define Data_Get_Struct(v,T,p) ((p)=(T *)DATA_PTR(v))

VALUE rb_data_typed_object_wrap(VALUE, void *, const rb_data_type_t *);
void *rb_data_typed_object_zalloc(VALUE, size_t, const rb_data_type_t *, VALUE *);
int rb_typeddata_is_kind_of(VALUE, const rb_data_type_t *);
void *rb_check_typeddata(VALUE, const rb_data_type_t *);
void *sp_cext_data_ptr(VALUE);
void **sp_cext_data_slot(VALUE);
const rb_data_type_t *sp_cext_data_type(VALUE);
#define TypedData_Wrap_Struct(k,t,p) rb_data_typed_object_wrap((k),(p),(t))
#define TypedData_Make_Struct(k,T,t,p) ({ VALUE _v; (p)=(T *)rb_data_typed_object_zalloc((k),sizeof(T),(t),&_v); _v; })
#define Check_TypedStruct(v,t) rb_check_typeddata((VALUE)(v),(t))
#define TypedData_Get_Struct(v,T,t,p) ((p)=(T *)Check_TypedStruct((v),(t)))
#define DATA_PTR(v) (*sp_cext_data_slot(v))
#define RTYPEDDATA_DATA(v) DATA_PTR(v)
#define RTYPEDDATA_GET_DATA(v) sp_cext_data_ptr(v)
#define RTYPEDDATA_TYPE(v) sp_cext_data_type(v)
char *sp_cext_string_ptr(VALUE);
long sp_cext_string_len(VALUE);
#define RSTRING_PTR(v) sp_cext_string_ptr(v)
#define RSTRING_LEN(v) sp_cext_string_len(v)
#define RSTRING_LENINT(v) rb_long2int(RSTRING_LEN(v))
#define RSTRING_END(v) (RSTRING_PTR(v) + RSTRING_LEN(v))
#define RSTRING_GETMEM(str, ptrvar, lenvar) \
    do { VALUE sp_str_ = (str); (ptrvar) = RSTRING_PTR(sp_str_); (lenvar) = RSTRING_LEN(sp_str_); } while (0)
/* characters of a UTF-8 String, bytes of a binary one; nil out of range */
VALUE rb_str_scrub(VALUE, VALUE);
VALUE rb_str_substr(VALUE, long, long);
long rb_str_strlen(VALUE);
VALUE rb_str_length(VALUE);
long rb_str_offset(VALUE, long);
VALUE rb_str_replace(VALUE, VALUE);
VALUE rb_str_dup(VALUE);
VALUE rb_str_new_shared(VALUE);
VALUE rb_str_new_static(const char *, long);
VALUE rb_str_subseq(VALUE, long, long);
VALUE rb_str_export_locale(VALUE);
VALUE rb_str_encode_ospath(VALUE);
VALUE rb_str_export(VALUE);
/* a frozen String of the same bytes and encoding: the String itself when it is frozen already */
VALUE rb_str_new_frozen(VALUE);
VALUE rb_str_inspect(VALUE str);
VALUE rb_str_dump(VALUE str);
VALUE rb_str_to_interned_str(VALUE);
/* CRuby's locale-independent ctype (ruby/internal/ctype.h) */
static inline int rb_isspace(int c) { return c == ' ' || ('\t' <= c && c <= '\r'); }
static inline int rb_isupper(int c) { return 'A' <= c && c <= 'Z'; }
static inline int rb_islower(int c) { return 'a' <= c && c <= 'z'; }
static inline int rb_isalpha(int c) { return rb_isupper(c) || rb_islower(c); }
static inline int rb_isdigit(int c) { return '0' <= c && c <= '9'; }
static inline int rb_isalnum(int c) { return rb_isalpha(c) || rb_isdigit(c); }
static inline int rb_isxdigit(int c) { return rb_isdigit(c) || ('a' <= c && c <= 'f') || ('A' <= c && c <= 'F'); }
static inline int rb_tolower(int c) { return rb_isupper(c) ? c + ('a' - 'A') : c; }
static inline int rb_toupper(int c) { return rb_islower(c) ? c - ('a' - 'A') : c; }
#define ISSPACE rb_isspace
#define ISUPPER rb_isupper
#define ISLOWER rb_islower
#define ISALPHA rb_isalpha
#define ISDIGIT rb_isdigit
#define ISALNUM rb_isalnum
#define ISXDIGIT rb_isxdigit
#define TOLOWER rb_tolower
#define TOUPPER rb_toupper
char *sp_cext_string_cstr(VALUE);
#define StringValuePtr(v) sp_cext_string_ptr((v))
#define StringValueCStr(v) sp_cext_string_cstr((v))
VALUE rb_str_cat(VALUE, const char *, long);
VALUE rb_str_cat_cstr(VALUE, const char *);
VALUE rb_str_concat(VALUE, VALUE);
#define rb_str_cat2 rb_str_cat_cstr
#define rb_str_buf_cat rb_str_cat
#define rb_str_buf_cat2 rb_str_cat_cstr
/* a String filled in place through RSTRING_PTR: grown or cut to a length,
   checked writable, or set to the length the extension wrote */
VALUE rb_str_resize(VALUE, long);
VALUE rb_str_times(VALUE, VALUE);
VALUE rb_str_split(VALUE, const char *);
VALUE rb_str_locktmp(VALUE);
VALUE rb_str_unlocktmp(VALUE);
void rb_str_modify(VALUE);
void rb_str_modify_expand(VALUE, long);
void rb_str_set_len(VALUE, long);
VALUE rb_str_tmp_new(long);
VALUE rb_str_buf_new(long);
VALUE rb_str_append(VALUE, VALUE);
VALUE rb_str_buf_append(VALUE, VALUE);
/* $VERBOSE is CRuby's default false: rb_warn prints, rb_warning does not */
typedef enum {
    RB_WARN_CATEGORY_NONE, RB_WARN_CATEGORY_DEPRECATED, RB_WARN_CATEGORY_EXPERIMENTAL,
    RB_WARN_CATEGORY_PERFORMANCE, RB_WARN_CATEGORY_STRICT_UNUSED_BLOCK
} rb_warning_category_t;
void rb_category_warn(rb_warning_category_t, const char *, ...);
void rb_category_warning(rb_warning_category_t, const char *, ...);
void rb_warn(const char *, ...);
void rb_warning(const char *, ...);
VALUE rb_str_plus(VALUE, VALUE);
int rb_str_cmp(VALUE, VALUE);
VALUE rb_str_equal(VALUE, VALUE);
ID rb_sym2id(VALUE);
VALUE rb_id2sym(ID);
VALUE rb_id2str(ID);
VALUE rb_sym2str(VALUE);
VALUE rb_sym_to_s(VALUE);
int rb_proc_arity(VALUE);
ID rb_frame_this_func(void);
int rb_block_given_p(void);
void rb_need_block(void);
VALUE rb_block_proc(void);
/* an anonymous Struct class (the name must be NULL), named by the constant Init binds it to; the members end in
   NULL. rb_struct_new takes one value for each. */
VALUE rb_struct_define(const char *, ...);
VALUE rb_struct_alloc(VALUE, VALUE);
VALUE rb_struct_new(VALUE, ...);
#define rb_struct_alloc_noinit rb_obj_alloc
VALUE sp_cext_struct_get(VALUE, int);
#define RSTRUCT_GET(s, i) sp_cext_struct_get((VALUE)(s), (i))
#define NORETURN(x) __attribute__((__noreturn__)) x
VALUE rb_yield_splat(VALUE);
VALUE rb_yield_block(VALUE, VALUE, int, const VALUE *, VALUE);
VALUE rb_each(VALUE);
VALUE rb_yield(VALUE);
VALUE rb_yield_values(int, ...);
VALUE rb_yield_values2(int, const VALUE *);
void rb_gc(void);
struct timeval;
int rb_wait_for_single_fd(int, int, struct timeval *);
int rb_thread_wait_fd(int);
int rb_thread_fd_writable(int);
void rb_gc_start(void);

VALUE rb_ary_new(void);
VALUE rb_range_new(VALUE, VALUE, int);
int rb_range_values(VALUE, VALUE *, VALUE *, int *);
VALUE rb_hash(VALUE);
VALUE rb_hash_new(void);
VALUE rb_hash_new_capa(long);
VALUE rb_hash_aset(VALUE, VALUE, VALUE);
void rb_hash_bulk_insert(long, const VALUE *, VALUE);
typedef VALUE rb_hash_update_func(VALUE, VALUE, VALUE);
VALUE rb_hash_update_by(VALUE, VALUE, rb_hash_update_func *);
VALUE rb_ary_new_capa(long);
#define rb_ary_new2 rb_ary_new_capa
VALUE rb_ary_new_from_args(long, ...);
#define rb_ary_new3 rb_ary_new_from_args
VALUE rb_ary_new_from_values(long, const VALUE *);
#define rb_ary_new4 rb_ary_new_from_values
VALUE rb_ary_subseq(VALUE, long, long);
VALUE rb_ary_dup(VALUE ary);
VALUE rb_ary_freeze(VALUE ary);
VALUE rb_assoc_new(VALUE key, VALUE value);
VALUE rb_ary_plus(VALUE, VALUE);
VALUE rb_ary_concat(VALUE, VALUE);
VALUE rb_ary_replace(VALUE, VALUE);
VALUE rb_hash_aref(VALUE, VALUE);
/* the value, or nil (lookup2: the fallback) without the Hash's default */
VALUE rb_hash_lookup(VALUE, VALUE);
int rb_get_kwargs(VALUE, const ID *, int, int, VALUE *);
VALUE rb_hash_lookup2(VALUE, VALUE, VALUE);
VALUE rb_hash_fetch(VALUE hash, VALUE key);
VALUE rb_hash_delete(VALUE hash, VALUE key);
VALUE rb_hash_dup(VALUE);
VALUE rb_hash_set_ifnone(VALUE hash, VALUE value);
#define RHASH_SET_IFNONE(h, v) rb_hash_set_ifnone((VALUE)(h), (VALUE)(v))
VALUE rb_extract_keywords(VALUE *);
VALUE rb_hash_clear(VALUE);
VALUE rb_hash_freeze(VALUE);
/* the callback answers ST_CONTINUE or ST_STOP */
void rb_hash_foreach(VALUE, int (*)(VALUE, VALUE, VALUE), VALUE);
size_t sp_cext_hash_size(VALUE);
size_t rb_hash_size_num(VALUE);
VALUE rb_hash_size(VALUE);
#define RHASH_SIZE(hash) sp_cext_hash_size((VALUE)(hash))
#define RHASH_EMPTY_P(hash) (RHASH_SIZE(hash) == 0)
VALUE rb_ary_push(VALUE, VALUE);
VALUE rb_ary_cat(VALUE, const VALUE *, long);
VALUE rb_ary_pop(VALUE);
VALUE rb_ary_shift(VALUE ary);
VALUE rb_ary_unshift(VALUE ary, VALUE item);
VALUE rb_ary_clear(VALUE ary);
VALUE rb_ary_reverse(VALUE);
VALUE rb_ary_sort(VALUE);
VALUE rb_ary_sort_bang(VALUE);
void rb_ary_store(VALUE, long, VALUE);
VALUE rb_ary_resize(VALUE ary, long size);
VALUE rb_ary_delete_at(VALUE ary, long index);
VALUE rb_ary_aref(int, const VALUE *, VALUE);
VALUE rb_ary_entry(VALUE, long);
VALUE rb_ary_each(VALUE);
VALUE rb_ary_includes(VALUE, VALUE);
VALUE rb_ary_delete(VALUE, VALUE);
long sp_cext_array_len(VALUE);
#define RARRAY_LEN(v) sp_cext_array_len(v)
#define RARRAY_LENINT(v) rb_long2int(RARRAY_LEN(v))
#define rb_array_len sp_cext_array_len
#define RARRAY_AREF(v,i) rb_ary_entry((v),(i))
#define RARRAY_ASET(v,i,x) rb_ary_store((v),(i),(x))
/* Read-only snapshot for the current C call. Take a fresh snapshot after mutation. */
const VALUE *rb_array_const_ptr(VALUE);
#define RARRAY_CONST_PTR rb_array_const_ptr

extern VALUE rb_eException, rb_eStandardError, rb_eRuntimeError, rb_eTypeError;
extern VALUE rb_eArgError, rb_eRangeError, rb_eNoMemError, rb_eSystemCallError;
extern VALUE rb_eNotImpError, rb_eLoadError, rb_eNameError;
extern VALUE rb_eEOFError, rb_eFrozenError;
#define SP_CEXT_STANDARD_ERRORS(X) \
    X(rb_eIndexError, "IndexError") \
    X(rb_eKeyError, "KeyError") \
    X(rb_eIOError, "IOError") \
    X(rb_eNoMethodError, "NoMethodError") \
    X(rb_eZeroDivError, "ZeroDivisionError") \
    X(rb_eFloatDomainError, "FloatDomainError") \
    X(rb_eThreadError, "ThreadError") \
    X(rb_eEncodingError, "EncodingError") \
    X(rb_eStopIteration, "StopIteration") \
    X(rb_eRegexpError, "RegexpError") \
    X(rb_eLocalJumpError, "LocalJumpError")
#define SP_CEXT_DECLARE_ERROR(var, name) extern VALUE var;
SP_CEXT_STANDARD_ERRORS(SP_CEXT_DECLARE_ERROR)
#undef SP_CEXT_DECLARE_ERROR
VALUE rb_protect(VALUE (*)(VALUE), VALUE, int *);
VALUE rb_ensure(VALUE (*)(VALUE), VALUE, VALUE (*)(VALUE), VALUE);
VALUE rb_rescue(VALUE (*)(VALUE), VALUE, VALUE (*)(VALUE, VALUE), VALUE);
VALUE rb_rescue2(VALUE (*)(VALUE), VALUE, VALUE (*)(VALUE, VALUE), VALUE, ...);
VALUE rb_exc_new(VALUE, const char *, long);
VALUE rb_exc_new_cstr(VALUE, const char *);
#define rb_exc_new2 rb_exc_new_cstr
VALUE rb_exc_new_str(VALUE, VALUE);
#define rb_exc_new3 rb_exc_new_str
VALUE rb_make_backtrace(void);
VALUE rb_errinfo(void);
void rb_set_errinfo(VALUE);
#if defined(__GNUC__) || defined(__clang__)
#define SP_CEXT_NORETURN __attribute__((noreturn))
#else
#define SP_CEXT_NORETURN
#endif
void rb_memerror(void) SP_CEXT_NORETURN;
void ruby_malloc_size_overflow(size_t, size_t) SP_CEXT_NORETURN;
void rb_name_error(ID, const char *, ...) SP_CEXT_NORETURN;
void rb_raise(VALUE, const char *, ...) SP_CEXT_NORETURN;
/* super from a C method, reaching the method of its name an ancestor class
   the same extension defined in C */
VALUE rb_call_super(int, const VALUE *);
void rb_exc_raise(VALUE) SP_CEXT_NORETURN;
#define UNLIMITED_ARGUMENTS (-1)
void rb_check_arity(int, int, int);
void rb_notimplement(void) SP_CEXT_NORETURN;
int rb_cmpint(VALUE, VALUE, VALUE);
void rb_cmperr(VALUE, VALUE) SP_CEXT_NORETURN;
void rb_error_arity(int, int, int) SP_CEXT_NORETURN;
void rb_check_frozen(VALUE);
void rb_error_frozen_object(VALUE) SP_CEXT_NORETURN;
void rb_error_frozen(const char *) SP_CEXT_NORETURN;
void rb_jump_tag(int);
void rb_sys_fail_str(VALUE) SP_CEXT_NORETURN;
void rb_timespec_now(struct timespec *);
VALUE rb_time_new(time_t, long);
VALUE rb_time_nano_new(time_t, long);
VALUE rb_time_timespec_new(const struct timespec *, int);
int rb_cloexec_open(const char *, int, mode_t);
int rb_cloexec_dup(int);
int rb_cloexec_fcntl_dupfd(int, int);
void rb_fd_fix_cloexec(int);
void rb_sys_fail(const char *) SP_CEXT_NORETURN;
VALUE rb_syserr_new(int, const char *);
VALUE rb_syserr_new_str(int, VALUE);
void rb_syserr_fail(int, const char *) SP_CEXT_NORETURN;
void rb_syserr_fail_str(int, VALUE) SP_CEXT_NORETURN;
void rb_eof_error(void) SP_CEXT_NORETURN;
void rb_loaderror(const char *, ...) SP_CEXT_NORETURN;
void rb_bug(const char *, ...) SP_CEXT_NORETURN;
void rb_fatal(const char *, ...) SP_CEXT_NORETURN;

static inline int rb_long2int(long number) {
    if (number > INT_MAX) rb_raise(rb_eRangeError, "integer %ld too big to convert to 'int'", number);
    if (number < INT_MIN) rb_raise(rb_eRangeError, "integer %ld too small to convert to 'int'", number);
    return (int)number;
}
static inline size_t sp_cext_memsize(size_t size, size_t count) {
    if (size && count > SIZE_MAX / size)
        rb_raise(rb_eArgError, "malloc: possible integer overflow (%zu*%zu)", size, count);
    return size * count;
}

/* APIs requiring CRuby's layout or VM are deliberately diagnosed at the
 * call site. No dummy layout or unresolved linker symbol is supplied. */
#if defined(__GNUC__) || defined(__clang__)
#define SP_CEXT_REFUSED(reason) __attribute__((error(reason)))
#else
#define SP_CEXT_REFUSED(reason)
#endif
void *sp_cext_no_layout(VALUE) SP_CEXT_REFUSED("CRuby object layout is not provided by Spinel's C extension layer");
#define RBASIC(v) sp_cext_no_layout(v)
#define ROBJECT(v) sp_cext_no_layout(v)
#define RSTRUCT(v) sp_cext_no_layout(v)
#if defined(SP_CEXT_RECORDER) || defined(SP_CEXT)
#include "ruby/spinel_record.h"
#else
VALUE rb_eval_string_protect(const char *, int *) SP_CEXT_REFUSED("Ruby eval requires the C extension literal scanner");
VALUE rb_eval_string(const char *) SP_CEXT_REFUSED("Ruby eval requires the C extension literal scanner");
#endif
/* as CRuby's ruby.h reaches it through intern.h: jaro_winkler calls st_hash with ruby.h alone */
#include "ruby/st.h"

#ifdef __cplusplus
}
#endif
#endif
