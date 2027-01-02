/* Exception bridge over the generated translation unit's handler stack. */
#ifdef SP_CEXT
#include "sp_cext.h"
#include "sp_exc.h"
#include <ruby/encoding.h>
#include "sp_setjmp.h"
#include "sp_exc_ctx.h"
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#include <math.h>

void sp_exc_arm(jmp_buf);
void sp_exc_disarm(void);
const char *sp_exc_cur_cls(void);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
void sp_fiber_reraise(const char *, const char *, void *);
#ifndef SP_TLS_GROUP
extern SP_TLS void *sp_inflight_cause;
#endif
int sp_cext_handled_push(void *);
void sp_cext_handled_restore(int);
void sp_cext_resume_unwind(void);
int sp_cext_exception_p(sp_RbVal);
sp_RbVal sp_cext_box_exception(void *);
void sp_cext_exception_caught(void *);

VALUE rb_eException, rb_eStandardError, rb_eRuntimeError, rb_eTypeError;
VALUE rb_eArgError, rb_eRangeError, rb_eNoMemError, rb_eSystemCallError;
VALUE rb_eNotImpError, rb_eLoadError, rb_eNameError;
VALUE rb_eEOFError, rb_eFrozenError;
#define SP_CEXT_DEFINE_ERROR(var, name) VALUE var;
SP_CEXT_STANDARD_ERRORS(SP_CEXT_DEFINE_ERROR)
#undef SP_CEXT_DEFINE_ERROR
#define errinfo sp_cext_errinfo
static int initialized;
void (*sp_cext_warn_fn)(const char *) = NULL;
sp_RbVal (*sp_cext_exception_new_fn)(const char *, const char *) = NULL;

static VALUE named_class(const char *name) {
    sp_RbVal v = {SP_TAG_CLASS, SP_CLASS_BY_NAME, {.s = name}};
    return sp_cext_value(v);
}
void sp_cext_exceptions_init(void) {
    if (initialized) return;
    initialized = 1;
#define SP_CEXT_INIT_ERROR(var, name) var = named_class(&("\xff" name)[1]);
    SP_CEXT_STANDARD_ERRORS(SP_CEXT_INIT_ERROR)
#undef SP_CEXT_INIT_ERROR
    rb_eException = named_class(&("\xff" "Exception")[1]);
    rb_eStandardError = named_class(&("\xff" "StandardError")[1]);
    rb_eRuntimeError = named_class(&("\xff" "RuntimeError")[1]);
    rb_eTypeError = named_class(&("\xff" "TypeError")[1]);
    rb_eArgError = named_class(&("\xff" "ArgumentError")[1]);
    rb_eRangeError = named_class(&("\xff" "RangeError")[1]);
    rb_eNoMemError = named_class(&("\xff" "NoMemoryError")[1]);
    rb_eSystemCallError = named_class(&("\xff" "SystemCallError")[1]);
    rb_eNameError = named_class(&("\xff" "NameError")[1]);
    rb_eNotImpError = named_class(&("\xff" "NotImplementedError")[1]);
    rb_eLoadError = named_class(&("\xff" "LoadError")[1]);
    rb_eEOFError = named_class(&("\xff" "EOFError")[1]);
    rb_eFrozenError = named_class(&("\xff" "FrozenError")[1]);
}
VALUE sp_cext_no_method_error(void) { return named_class(&("\xff" "NoMethodError")[1]); }
static const char *class_name(VALUE klass) {
    sp_RbVal v = sp_cext_rbval(klass);
    if (v.tag == SP_TAG_CLASS) {
        if (v.cls_id == SP_CLASS_BY_NAME) return v.v.s;
        if (v.cls_id < 0 && sp_builtin_class_to_s(v.v.i)[0]) return sp_builtin_class_to_s(v.v.i);
        if (sp_obj_cls_name_fn) return sp_obj_cls_name_fn((int)v.v.i);
    }
    sp_raise_cls("TypeError", "exception class required");
}
static sp_Exception *exception(VALUE value) {
    sp_RbVal v = sp_cext_rbval(value);
    if (sp_cext_exception_p(v)) return v.v.p;
    sp_raise_cls("TypeError", "exception object required");
}
/* is this the error of a `super` with no parent method? */
int sp_cext_super_error(VALUE value) {
    sp_Exception *e = exception(value);
    const char *said = sp_exc_raise_msg(e);
    return said && !strncmp(said, "super: ", 7);
}
static VALUE box_exception(sp_Exception *e) {
    return sp_cext_value(sp_cext_box_exception(e));
}
static VALUE new_exception(const char *name, const char *message) {
    if (sp_user_exc_parent_fn && sp_user_exc_parent_fn(name)) {
        if (!sp_cext_exception_new_fn)
            sp_raise_cls("NotImplementedError", "C extension subclass allocator is not installed");
        return sp_cext_value(sp_cext_exception_new_fn(name, message));
    }
    return box_exception(sp_exc_new_for_catch(name, message));
}
VALUE rb_exc_new(VALUE klass, const char *message, long length) {
    if (length < 0) sp_raise_cls("ArgumentError", "negative string size");
    const char *name = class_name(klass);
    char *copy = sp_str_alloc((size_t)length);
    if (length) memcpy(copy, message, (size_t)length);
    SP_GC_ROOT_STR(copy);
    return new_exception(name, copy);
}
VALUE rb_exc_new_cstr(VALUE klass, const char *message) {
    return rb_exc_new(klass, message, (long)strlen(message));
}
VALUE rb_exc_new_str(VALUE klass, VALUE message) {
    StringValue(message);
    const char *text = sp_exc_msg_given(RSTRING_PTR(message));
    SP_GC_ROOT_STR(text);
    /* "" and a String with a NUL travel as other bytes: the exception is
     * handed the String itself, a frozen literal too */
    sp_RbVal value = sp_cext_rbval(message);
    sp_String *owner = value.tag == SP_TAG_OBJ && value.cls_id == SP_BUILTIN_STRBUF ?
        value.v.p : NULL;
    SP_GC_ROOT(owner);
    VALUE error = new_exception(class_name(klass), text);
    sp_exc_attach_msg(sp_cext_rbval(error).v.p, owner);
    return error;
}
const char *sp_poly_to_s(sp_RbVal);
const char *sp_poly_inspect(sp_RbVal);
/* printf's conversions, plus CRuby's "%"PRIsVALUE: an integer conversion
 * followed by \v takes a VALUE and prints its to_s, or its inspect with the
 * + flag. Each conversion is formatted on its own, so the argument list is
 * read by the conversion's own type. */
/* The text so far is the collector's, so one that a raise leaves is freed: a VALUE's to_s may raise. */
typedef struct { char *data; size_t length, capacity; } FormatText;
static void format_text_fin(void *p) { free(((FormatText *)p)->data); }
static void format_text_free(FormatText *out) {
    free(out->data);
    sp_gc_payload_resize(out, out->capacity, 0);
    *out = (FormatText){NULL, 0, 0};
}
static void format_raise(FormatText *out, const char *cls, const char *message) {
    format_text_free(out);
    sp_raise_cls(cls, message);
}
static void append(FormatText *out, const char *text, size_t n) {
    if (out->length + n + 1 > out->capacity) {
        size_t next = (out->length + n + 1) * 2;
        char *grown = realloc(out->data, next);
        if (!grown) format_raise(out, "NoMemoryError", "exception format allocation failed");
        sp_gc_payload_resize(out, out->capacity, next);
        out->data = grown; out->capacity = next;
    }
    memcpy(out->data + out->length, text, n); out->length += n; out->data[out->length] = 0;
}
/* The encoding of a formatted String so far, the length it had before, whether
 * its text is ASCII up to `seen`, and CRuby's 7-bit mark: set where two encodings
 * are compared and the text is ASCII, and not taken back by what is added later. */
typedef struct { int mode, ascii, marked; size_t before, seen; } FormatEncoding;
static int ascii_bytes(const char *text, size_t n) {
    for (size_t i = 0; i < n; i++) if ((unsigned char)text[i] > 127) return 0;
    return 1;
}
extern const char *sp_str_encode(const char *, int, sp_RbVal, sp_RbVal, sp_RbVal, sp_RbVal, sp_RbVal);
/* As CRuby adds a VALUE: text that is not ASCII sets the encoding of ASCII text
 * before it; after text that is not, it is converted with replacement characters */
static const char *encoded_value(FormatEncoding *enc, const char *out, size_t length, const char *text, int mode) {
    if (mode == enc->mode || !sp_str_byte_len(text)) return text;
    int plain = sp_str_ascii_only(text);
    if (enc->before + length) {
        if (enc->ascii) enc->ascii = ascii_bytes(out + enc->seen, length - enc->seen);
        enc->seen = length;
        if (enc->ascii) enc->marked = 1;
        if (plain) return text;
        if (enc->marked) { enc->mode = mode; return text; }
    }
    else {
        if (!plain) enc->mode = mode;
        return text;
    }
    if (enc->mode == SP_STR_BINARY) return text;
    sp_RbVal to = {SP_TAG_ENCODING, 0, {.s = enc->mode == SP_STR_UTF8 ? "UTF-8" : "US-ASCII"}};
    sp_RbVal replace = sp_cext_rbval(ID2SYM(rb_intern("replace"))), none = sp_cext_rbval(Qnil);
    return sp_str_encode(text, 1, to, none, replace, replace, none);
}
extern int sp_snprintf_ruby_float(char *, size_t, const char *, sp_float);
extern const char *sp_str_quote_unprintable(const char *, size_t, int);
/* One directive's flags, width and precision (-1 for none). */
typedef struct { int left, zero, plus, space, alt; long width, prec; } FormatField;
static void append_fill(FormatText *out, char ch, size_t n) {
    char fill[128];
    memset(fill, ch, sizeof fill);
    for (size_t part; n; n -= part) {
        part = n < sizeof fill ? n : sizeof fill;
        append(out, fill, part);
    }
}
static void append_field(FormatText *out, const FormatField *f, const char *sign, const char *text, size_t n) {
    size_t lead = strlen(sign), total = lead + n, pad = (size_t)f->width > total ? (size_t)f->width - total : 0;
    if (pad && !f->left && !f->zero) append_fill(out, ' ', pad);
    append(out, sign, lead);
    if (pad && !f->left && f->zero) append_fill(out, '0', pad);
    append(out, text, n);
    if (pad && f->left) append_fill(out, ' ', pad);
}
/* A number: an integer by the C library, a finite Float as Kernel#format has it. */
static void append_number(FormatText *out, const FormatField *f, char conversion, unsigned long long whole, double real) {
    char spec[64], piece[512], *text = piece, width[24] = "", prec[24] = "";
    int is_real = strchr("eEfgGaA", conversion) != NULL, is_signed = conversion == 'd';
    if (f->width) snprintf(width, sizeof width, "%ld", f->width);
    if (f->prec >= 0) snprintf(prec, sizeof prec, ".%ld", f->prec);
    snprintf(spec, sizeof spec, "%%%s%s%s%s%s%s%s%s%c", f->left ? "-" : "", f->zero && !f->left ? "0" : "", f->plus ? "+" : "", f->space && !f->plus ? " " : "",
             f->alt ? "#" : "", width, prec, is_real ? "" : "ll", conversion);
#define NUMBER(at, size) (is_real ? sp_snprintf_ruby_float(at, size, spec, real) : is_signed ? snprintf(at, size, spec, (long long)whole) : snprintf(at, size, spec, whole))
    int n = NUMBER(piece, sizeof piece);
    if (n >= (int)sizeof piece) {
        text = malloc((size_t)n + 1);
        if (!text) { format_text_free(out); rb_memerror(); }
        NUMBER(text, (size_t)n + 1);
    }
#undef NUMBER
    if (n < 0) format_raise(out, "ArgumentError", "invalid exception format");
    append(out, text, (size_t)n);
    if (text != piece) free(text);
}
static const char *format_encoded(const char *fmt, va_list args, size_t *bytes, FormatEncoding *enc) {
    FormatText *out = sp_gc_alloc(sizeof *out, format_text_fin, NULL);
    SP_GC_ROOT(out);
    append(out, "", 0);
    for (const char *p = fmt; *p;) {
        if (*p != '%') { const char *q = strchr(p, '%'); size_t n = q ? (size_t)(q - p) : strlen(p); append(out, p, n); p += n; continue; }
        if (p[1] == '%') { append(out, "%", 1); p += 2; continue; }
        const char *start = p++;
        FormatField field = {0, 0, 0, 0, 0, 0, -1};
        for (;; p++) {
            if (*p == '-') field.left = 1;
            else if (*p == '0') field.zero = 1;
            else if (*p == '+') field.plus = 1;
            else if (*p == ' ') field.space = 1;
            else if (*p == '#') field.alt = 1;
            else break;
        }
        if (*p == '*') { field.width = va_arg(args, int); p++; }
        else field.width = strtol(p, (char **)&p, 10);
        if (field.width < 0) { field.left = 1; field.width = -field.width; }
        if (*p == '.') {
            p++;
            if (*p == '*') { field.prec = va_arg(args, int); p++; if (field.prec < 0) field.prec = -1; }
            else field.prec = *p >= '0' && *p <= '9' ? strtol(p, (char **)&p, 10) : 0;
        }
        if (field.width > INT_MAX || field.prec > INT_MAX) format_raise(out, "ArgumentError", "format field too long");
        const char *modifier = p;
        int longs = 0, size_t_arg = 0, short_arg = 0;
        for (;; p++) {
            if (*p == 'l') longs++;
            else if (*p == 'z' || *p == 't' || *p == 'j') size_t_arg = 1;
            else if (*p == 'h') short_arg = 1;
            else if (*p == 'L' || *p == 'q') longs = 2;
            else break;
        }
        char conversion = *p;
        /* Do not let an unsupported length select the wrong va_arg type. */
        if (bytes && p != modifier) {
            size_t m = (size_t)(p - modifier);
            int integer = conversion && strchr("diuxXo", conversion);
            int real = conversion && strchr("eEfFgGaA", conversion);
            if (!(integer && ((m == 1 && strchr("lhzt", *modifier)) ||
                              (m == 2 && (*modifier == 'l' || *modifier == 'h') && modifier[1] == *modifier))) &&
                !(conversion == 'c' && m == 1 && *modifier == 'l') &&
                !(real && m == 1 && (*modifier == 'L' || *modifier == 'l')))
                format_raise(out, "ArgumentError", "unsupported rb_sprintf length");
        }
        if (!conversion) format_raise(out, "ArgumentError", "invalid exception format");
        p++;
        if ((conversion == 'i' || conversion == 'd') && *p == '\v') {
            p++;
            if (bytes && ((size_t)(p - 1 - modifier) != sizeof PRIiPTR - 1 || memcmp(modifier, PRIiPTR, sizeof PRIiPTR - 1)))
                format_raise(out, "ArgumentError", "unsupported VALUE format");
            VALUE value = va_arg(args, VALUE);
            const char *text = field.plus ? sp_poly_inspect(sp_cext_rbval(value)) : sp_poly_to_s(sp_cext_rbval(value));
            if (bytes && field.space && !field.plus) { /* (escaped where it has an unprintable character) */
                int mode = sp_str_encoding_mode_of(text);
                SP_GC_ROOT_STR(text);
                text = sp_str_apply_encoding(sp_str_quote_unprintable(text, sp_str_byte_len(text), mode != SP_STR_UTF8), mode);
            }
            if (enc) {
                /* (the to_s of a number, true, false or a Symbol is US-ASCII) */
                sp_RbVal from = sp_cext_rbval(value);
                int mode = from.tag != SP_TAG_OBJ && !sp_rbval_is_string(from) && sp_str_ascii_only(text) ? SP_STR_US_ASCII : sp_str_encoding_mode_of(text);
                text = encoded_value(enc, out->data, out->length, text, mode);
            }
            size_t n = sp_str_byte_len(text);
            if (bytes && memchr(text, 0, n)) format_raise(out, "ArgumentError", "string contains null byte");
            if (field.prec >= 0 && (size_t)field.prec < n) n = (size_t)field.prec;
            append_field(out, &field, "", text, n);
            continue;
        }
        switch (conversion) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
            int is_signed = conversion == 'd' || conversion == 'i';
            unsigned long long whole;
            if (is_signed) {
                long long v = *modifier == 't' ? va_arg(args, ptrdiff_t) : *modifier == 'z' ? va_arg(args, ssize_t) : size_t_arg ? va_arg(args, intmax_t) :
                              longs >= 2 ? va_arg(args, long long) : longs ? va_arg(args, long) : va_arg(args, int);
                whole = (unsigned long long)(short_arg ? (short)v : v);
            }
            else {
                whole = size_t_arg ? va_arg(args, size_t) : longs >= 2 ? va_arg(args, unsigned long long) : longs ? va_arg(args, unsigned long) : va_arg(args, unsigned int);
                if (short_arg) whole = (unsigned short)whole;
            }
            if (conversion == 'o' && !whole && !field.prec) append_field(out, &field, "", "", 0);
            else append_number(out, &field, is_signed ? 'd' : conversion, whole, 0);
            break;
        }
        case 'c': {
            char ch = (char)va_arg(args, int);
            append_field(out, &field, "", &ch, 1);
            break;
        }
        case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A': {
            double v = longs >= 2 ? (double)va_arg(args, long double) : va_arg(args, double);
            if (isfinite(v)) append_number(out, &field, conversion == 'F' ? 'f' : conversion, 0, v);
            else append_field(out, &field, v < 0 ? "-" : field.plus ? "+" : field.space ? " " : "", isnan(v) ? "NaN" : "Inf", 3);
            break;
        }
        case 's': {
            const char *text = va_arg(args, const char *);
            if (!text) text = "(null)";
            append_field(out, &field, field.prec >= 0 ? "" : field.plus ? "+" : field.space ? " " : "", text,
                         field.prec >= 0 ? strnlen(text, (size_t)field.prec) : strlen(text));
            break;
        }
        case 'p': {
            char digits[2 * sizeof(void *) + 1];
            snprintf(digits, sizeof digits, "%0*" PRIxPTR, (int)(2 * sizeof(void *)), (uintptr_t)va_arg(args, void *));
            field.zero = 0;
            append_field(out, &field, "0x", digits, sizeof digits - 1);
            break;
        }
        default: format_raise(out, "ArgumentError", "invalid exception format");
        }
    }
    if (bytes) *bytes = out->length;
    char *s = sp_str_alloc(out->length);
    memcpy(s, out->data, out->length + 1);
    format_text_free(out);
    return s;
}
static const char *format(const char *fmt, va_list args, size_t *bytes) {
    return format_encoded(fmt, args, bytes, NULL);
}
VALUE rb_vsprintf(const char *fmt, va_list args) {
    size_t bytes;
    FormatEncoding enc = {SP_STR_BINARY, 1, 0, 0, 0};
    const char *s = format_encoded(fmt, args, &bytes, &enc);
    SP_GC_ROOT_STR(s);
    VALUE result = rb_str_new(s, (long)bytes);
    if (enc.mode != SP_STR_BINARY) sp_String_force_encoding(sp_cext_rbval(result).v.p, enc.mode);
    return result;
}
VALUE rb_sprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    VALUE result = rb_vsprintf(fmt, args);
    va_end(args);
    return result;
}
VALUE rb_str_vcatf(VALUE dst, const char *fmt, va_list args) {
    size_t bytes;
    const char *text = RSTRING_PTR(dst);
    rb_check_frozen(dst);
    int mode = sp_str_encoding_mode_of(text);
    FormatEncoding enc = {mode, sp_str_ascii_only(text), 0, sp_str_byte_len(text), 0};
    const char *s = format_encoded(fmt, args, &bytes, &enc);
    SP_GC_ROOT_STR(s);
    rb_str_cat(dst, s, (long)bytes);
    if (enc.mode != mode) sp_String_force_encoding(sp_cext_rbval(dst).v.p, enc.mode);
    return dst;
}
VALUE rb_str_catf(VALUE dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    VALUE result = rb_str_vcatf(dst, fmt, args);
    va_end(args);
    return result;
}
static VALUE encoded_format(rb_encoding *encoding, const char *fmt, va_list args) {
    size_t bytes;
    const char *s = format(fmt, args, &bytes);
    SP_GC_ROOT_STR(s);
    return rb_enc_str_new(s, (long)bytes, encoding);
}
VALUE rb_enc_sprintf(rb_encoding *encoding, const char *fmt, ...) {
    va_list args; va_start(args, fmt);
    VALUE result = encoded_format(encoding, fmt, args); va_end(args);
    return result;
}
void rb_enc_raise(rb_encoding *encoding, VALUE klass, const char *fmt, ...) {
    va_list args; va_start(args, fmt);
    VALUE message = encoded_format(encoding, fmt, args); va_end(args);
    const char *text = sp_exc_msg_given(RSTRING_PTR(message));
    SP_GC_ROOT_STR(text);
    VALUE error = new_exception(class_name(klass), text);
    sp_exc_attach_msg(exception(error), sp_cext_rbval(message).v.p);
    rb_exc_raise(error);
}
void rb_name_error(ID id, const char *fmt, ...) {
    va_list args; va_start(args, fmt);
    size_t bytes;
    const char *s = format(fmt, args, &bytes); va_end(args);
    SP_GC_ROOT_STR(s);
    VALUE message = rb_str_new(s, (long)bytes);
    const char *text = sp_exc_msg_given(RSTRING_PTR(message));
    SP_GC_ROOT_STR(text);
    VALUE error = new_exception("NameError", text);
    sp_Exception *e = exception(error);
    sp_exc_attach_msg(e, sp_cext_rbval(message).v.p);
    e->xname = sp_cext_rbval(ID2SYM(id));
    rb_exc_raise(error);
}
void rb_raise(VALUE klass, const char *fmt, ...) {
    const char *name = class_name(klass);
    va_list args; va_start(args, fmt);
    const char *message = format(fmt, args, NULL); va_end(args);
    SP_GC_ROOT_STR(message);
    rb_exc_raise(new_exception(name, message));
}
void rb_eof_error(void) { rb_raise(rb_eEOFError, "end of file reached"); }
void rb_loaderror(const char *fmt, ...) {
    va_list args; va_start(args, fmt);
    const char *message = format(fmt, args, NULL); va_end(args);
    SP_GC_ROOT_STR(message);
    rb_exc_raise(new_exception(class_name(rb_eLoadError), message));
}
/* without CRuby's "file:line: " prefix: the Ruby frame that called the extension is not known here */
static void print_warning(const char *fmt, va_list args) {
    const char *message = format(fmt, args, NULL);
    if (!sp_cext_warn_fn) { fprintf(stderr, "warning: %s\n", message); return; }
    SP_GC_ROOT_STR(message);
    size_t n = sp_str_byte_len(message);
    char *line = sp_str_alloc(n + 10);
    memcpy(line, "warning: ", 9);
    memcpy(line + 9, message, n);
    line[n + 9] = '\n';
    line[n + 10] = 0;
    SP_GC_ROOT_STR(line);
    sp_cext_warn_fn(line);
}
void rb_warn(const char *fmt, ...) {
    va_list args; va_start(args, fmt);
    print_warning(fmt, args); va_end(args);
}
void rb_warning(const char *fmt, ...) { (void)fmt; }
sp_bool sp_warning_enabled(const char *);
void rb_category_warn(rb_warning_category_t category, const char *fmt, ...) {
    const char *name;
    switch(category) {
    case RB_WARN_CATEGORY_DEPRECATED: name="deprecated"; break;
    case RB_WARN_CATEGORY_EXPERIMENTAL: name="experimental"; break;
    case RB_WARN_CATEGORY_PERFORMANCE: name="performance"; break;
    case RB_WARN_CATEGORY_STRICT_UNUSED_BLOCK: name="strict_unused_block"; break;
    default: name=NULL; break;
    }
    if(name && !sp_warning_enabled(name))return;
    va_list args; va_start(args, fmt);
    print_warning(fmt, args); va_end(args);
}
void rb_category_warning(rb_warning_category_t category, const char *fmt, ...) {
    (void)category; (void)fmt;
}
void rb_notimplement(void) {
    rb_raise(rb_eNotImpError, "function is unimplemented on this machine");
}
void rb_error_arity(int argc, int min, int max) {
    if (min == max) rb_raise(rb_eArgError, "wrong number of arguments (given %d, expected %d)", argc, min);
    if (max == UNLIMITED_ARGUMENTS) rb_raise(rb_eArgError, "wrong number of arguments (given %d, expected %d+)", argc, min);
    rb_raise(rb_eArgError, "wrong number of arguments (given %d, expected %d..%d)", argc, min, max);
}
void rb_exc_raise(VALUE value) {
    sp_Exception *e = exception(value);
    sp_cext_set_errinfo(value);
    sp_fiber_reraise(e->cls_name, sp_exc_raise_msg(e), e);
    abort();
}
VALUE rb_make_backtrace(void) { return sp_cext_value(sp_cext_backtrace()); }
VALUE rb_errinfo(void) { return errinfo; }
void rb_set_errinfo(VALUE value) {
    if (!NIL_P(value)) (void)exception(value);
    sp_cext_set_errinfo(value);
}
/* CRuby's tags: what rb_protect answers, and rb_jump_tag passes on */
enum { TAG_RETURN = 1, TAG_BREAK = 2, TAG_RAISE = 6, TAG_THROW = 7, TAG_FATAL = 8 };
static int unwind_tag(int kind) {
    /* (a top-level proc's return, which ends the script, is SP_UNWIND_EXIT) */
    return kind == SP_UNWIND_THROW ? TAG_THROW : kind == SP_UNWIND_BREAK ? TAG_BREAK :
           kind == SP_UNWIND_PROCRET || kind == SP_UNWIND_EXIT ? TAG_RETURN : TAG_FATAL;
}
/* rb_protect; a throw, a break or a return that left the body is in *left */
static VALUE protect(VALUE (*body)(VALUE), VALUE argument, int *state, sp_unwind_state *left) {
    sp_cext_exceptions_init();
    void *cause = sp_inflight_cause;
    SP_GC_ROOT(cause);
    const int roots = sp_gc_nroots, handled = sp_rescue_sp;
    left->kind = SP_UNWIND_NONE;
    /* The body may store handles in the caller's struct for cleanup. The
       result can be an opaque C pointer, so it is not read as a VALUE. */
    sp_cext_arena_mark checkpoint = sp_cext_arena_snapshot();
    checkpoint.handles = SP_CEXT_KEEP_PINS;
    jmp_buf frame;
    if (setjmp(frame) == 0) {
        sp_exc_arm(frame);
        sp_exc_cextmark[sp_exc_top - 1].handles = SP_CEXT_KEEP_PINS;
        VALUE result = body(argument);
        sp_exc_disarm();
        sp_cext_arena_restore(checkpoint);
        sp_gc_nroots = roots;
        *state = 0;
        return result;
    }
    *left = sp_unwind_pause();
    const char *cls = sp_exc_cur_cls(), *message = sp_exc_cur_msg();
    sp_Exception *object = sp_exc_cur_obj();
    sp_exc_disarm();
    sp_cext_arena_restore(checkpoint);
    sp_gc_nroots = roots;
    sp_rescue_sp = handled;
    sp_inflight_cause = cause;
    if (left->kind != SP_UNWIND_NONE) {
        sp_cext_jumped = (sp_cext_jump){left->kind, left->target, left->exc_top, left->home};
        *state = unwind_tag(left->kind);
        return Qnil;
    }
    SP_GC_ROOT_STR(message);
    SP_GC_ROOT(object);
    if (!object) object = sp_cext_rbval(new_exception(cls, message)).v.p;
    sp_cext_exception_caught(object);
    sp_cext_set_errinfo(box_exception(object));
    *state = !strcmp(cls, "fatal") ? TAG_FATAL : TAG_RAISE;
    return Qnil;
}
VALUE rb_protect(VALUE (*body)(VALUE), VALUE argument, int *state) {
    int tag;
    sp_unwind_state left;
    VALUE result = protect(body, argument, &tag, &left);
    if (state) *state = tag;
    return result;
}
void rb_jump_tag(int state) {
    if (!state) return;
    if (sp_cext_jumped.kind != SP_UNWIND_NONE && state == unwind_tag(sp_cext_jumped.kind)) {
        sp_unwind_restore_jump(&sp_cext_jumped);
        sp_cext_resume_unwind();
    }
    rb_exc_raise(errinfo);
}
VALUE rb_ensure(VALUE (*body)(VALUE), VALUE arg, VALUE (*ensure)(VALUE), VALUE ensure_arg) {
    int state;
    sp_unwind_state left;
    VALUE result = protect(body, arg, &state, &left);
    if (left.kind != SP_UNWIND_NONE) {
        SP_GC_ROOT_RBVAL(left.value);
        ensure(ensure_arg); /* An exit here supersedes the body's. */
        sp_unwind_restore(&left);
        sp_cext_resume_unwind();
    }
    VALUE raised = errinfo;
    sp_RbVal saved = sp_cext_rbval(raised);
    SP_GC_ROOT_RBVAL(saved);
    int handled = state ? sp_cext_handled_push(exception(raised)) : -1;
    ensure(ensure_arg); /* An exception here supersedes the body's exception. */
    if (handled >= 0) sp_cext_handled_restore(handled);
    if (state) rb_exc_raise(sp_cext_value(saved));
    return result;
}
static VALUE rescue(VALUE (*body)(VALUE), VALUE arg, VALUE (*handler)(VALUE, VALUE),
                    VALUE handler_arg, VALUE klass, va_list *classes) {
    sp_cext_exceptions_init();
    sp_RbVal prior = sp_cext_rbval(errinfo); SP_GC_ROOT_RBVAL(prior);
    int state;
    sp_unwind_state left;
    VALUE result = protect(body, arg, &state, &left);
    if (!state) { if (classes) va_end(*classes); return result; }
    if (left.kind != SP_UNWIND_NONE) { if (classes) va_end(*classes); rb_jump_tag(state); }
    sp_Exception *e = exception(errinfo);
    int matches = 0;
    if (classes) {
        for (VALUE k; (k = va_arg(*classes, VALUE)) != 0;)
            if (state != 8 && sp_exc_is_a(e, class_name(k))) matches = 1;
        va_end(*classes);
    }
    else matches = state != 8 && sp_exc_is_a(e, class_name(klass));
    if (matches) {
        int handled = sp_cext_handled_push(e);
        result = handler ? handler(handler_arg, errinfo) : Qnil;
        sp_cext_handled_restore(handled);
        sp_cext_set_errinfo(sp_cext_value(prior));
        return result;
    }
    rb_jump_tag(state);
    abort();
}
VALUE rb_rescue(VALUE (*body)(VALUE), VALUE arg, VALUE (*handler)(VALUE, VALUE), VALUE handler_arg) {
    sp_cext_exceptions_init();
    return rescue(body, arg, handler, handler_arg, rb_eStandardError, NULL);
}
VALUE rb_rescue2(VALUE (*body)(VALUE), VALUE arg, VALUE (*handler)(VALUE, VALUE), VALUE handler_arg, ...) {
    va_list classes; va_start(classes, handler_arg);
    return rescue(body, arg, handler, handler_arg, Qnil, &classes);
}

sp_Exception *sp_syserr_new_v(sp_int, const sp_RbVal *);
void rb_sys_fail_str(VALUE message) {
    int error = errno;
    sp_RbVal args[] = {sp_cext_rbval(message), sp_box_int(error)};
    rb_exc_raise(box_exception(sp_syserr_new_v(2, args)));
}
void rb_sys_fail(const char *message) {
    int error = errno;
    const char *cls = sp_errno_class_name(error);
    sp_raise_cls(cls, message ? sp_sprintf("%s - %s", strerror(error), message) : strerror(error));
}
sp_Exception *sp_syserr_new_v(sp_int, const sp_RbVal *);
VALUE rb_syserr_new_str(int error, VALUE message) {
    sp_RbVal args[] = {sp_cext_rbval(message), sp_box_int(error)};
    return box_exception(sp_syserr_new_v(2, args));
}
VALUE rb_syserr_new(int error, const char *message) {
    return rb_syserr_new_str(error, message ? rb_utf8_str_new_cstr(message) : Qnil);
}
void rb_syserr_fail(int error, const char *message) {
    rb_exc_raise(rb_syserr_new(error, message));
}
void rb_syserr_fail_str(int error, VALUE message) {
    rb_exc_raise(rb_syserr_new_str(error, message));
}
static void fatal_message(const char *prefix, const char *fmt, va_list args) {
    fputs(prefix, stderr); vfprintf(stderr, fmt, args); fputc('\n', stderr); abort();
}
void rb_bug(const char *fmt, ...) {
    va_list args; va_start(args, fmt); fatal_message("[BUG] ", fmt, args); abort();
}
void rb_fatal(const char *fmt, ...) {
    va_list args; va_start(args, fmt);
    const char *message = format(fmt, args, NULL); va_end(args);
    sp_raise_cls("fatal", message);
}
#endif /* SP_CEXT: do not export rb_* symbols into a host CRuby extension. */
