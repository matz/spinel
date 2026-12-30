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

void sp_exc_arm(jmp_buf);
void sp_exc_disarm(void);
const char *sp_exc_cur_cls(void);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
void sp_fiber_reraise(const char *, const char *, void *);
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
static void append(char **out, size_t *length, size_t *capacity, const char *text, size_t n) {
    if (*length + n + 1 > *capacity) {
        size_t next = (*length + n + 1) * 2;
        char *grown = realloc(*out, next);
        if (!grown) { free(*out); sp_raise_cls("NoMemoryError", "exception format allocation failed"); }
        *out = grown; *capacity = next;
    }
    memcpy(*out + *length, text, n); *length += n; (*out)[*length] = 0;
}
static const char *format(const char *fmt, va_list args, size_t *bytes) {
    char *out = NULL; size_t length = 0, capacity = 0;
    append(&out, &length, &capacity, "", 0);
    for (const char *p = fmt; *p;) {
        if (*p != '%') { const char *q = strchr(p, '%'); size_t n = q ? (size_t)(q - p) : strlen(p); append(&out, &length, &capacity, p, n); p += n; continue; }
        if (p[1] == '%') { append(&out, &length, &capacity, "%", 1); p += 2; continue; }
        const char *start = p++;
        int plus = 0;
        while (*p && strchr("-+ #0", *p)) { if (*p == '+') plus = 1; p++; }
        const char *width = p;
        int star = 0;
        if (*p == '*') { star++; p++; } else while (*p >= '0' && *p <= '9') p++;
        if (*p == '.') { p++; if (*p == '*') { star++; p++; } else while (*p >= '0' && *p <= '9') p++; }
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
                !(real && m == 1 && (*modifier == 'L' || *modifier == 'l')))
                sp_raise_cls("ArgumentError", "unsupported rb_sprintf length");
        }
        if (!conversion) sp_raise_cls("ArgumentError", "invalid exception format");
        p++;
        char spec[64]; size_t spec_length = (size_t)(p - start);
        if (spec_length >= sizeof spec) sp_raise_cls("ArgumentError", "invalid exception format");
        memcpy(spec, start, spec_length); spec[spec_length] = 0;
        int widths[2] = {0, 0};
        for (int i = 0; i < star; i++) widths[i] = va_arg(args, int);
        if ((conversion == 'i' || conversion == 'd') && *p == '\v') {
            p++;
            if (bytes && strcmp(spec + (modifier - start), PRIiPTR))
                sp_raise_cls("ArgumentError", "unsupported VALUE format");
            VALUE value = va_arg(args, VALUE);
            const char *text = plus ? sp_poly_inspect(sp_cext_rbval(value)) : sp_poly_to_s(sp_cext_rbval(value));
            const char *dot = memchr(width, '.', (size_t)(modifier - width));
            long field = *width == '*' ? widths[0] : strtol(width, NULL, 10);
            long limit = !dot ? -1 : dot[1] == '*' ? widths[star - 1] : strtol(dot + 1, NULL, 10);
            if (field > INT_MAX || field < -INT_MAX || limit > INT_MAX) {
                free(out);
                sp_raise_cls("ArgumentError", "VALUE field too long");
            }
            size_t n = sp_str_byte_len(text);
            if (limit >= 0 && (size_t)limit < n) n = (size_t)limit;
            size_t pad = (size_t)labs(field) > n ? (size_t)labs(field) - n : 0;
            int left = field < 0 || memchr(start, '-', (size_t)(width - start));
            if (left) append(&out, &length, &capacity, text, n);
            if (pad) {
                char fill[128];
                memset(fill, !left && memchr(start, '0', (size_t)(width - start)) ? '0' : ' ', sizeof fill);
                while (pad) {
                    size_t chunk = pad < sizeof fill ? pad : sizeof fill;
                    append(&out, &length, &capacity, fill, chunk);
                    pad -= chunk;
                }
            }
            if (!left) append(&out, &length, &capacity, text, n);
            continue;
        }
        char piece[512]; int n;
#define PIECE(arg) (star == 2 ? snprintf(piece, sizeof piece, spec, widths[0], widths[1], arg) : \
                    star == 1 ? snprintf(piece, sizeof piece, spec, widths[0], arg) : snprintf(piece, sizeof piece, spec, arg))
        switch (conversion) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'c':
            if (*modifier == 't' && (conversion == 'd' || conversion == 'i'))
                n = PIECE(va_arg(args, ptrdiff_t));
            else if (*modifier == 'z' && (conversion == 'd' || conversion == 'i'))
                n = PIECE(va_arg(args, ssize_t));
            else if (size_t_arg) n = PIECE(va_arg(args, size_t));
            else if (longs >= 2) n = PIECE(va_arg(args, long long));
            else if (longs == 1) n = PIECE(va_arg(args, long));
            else { (void)short_arg; n = PIECE(va_arg(args, int)); }
            break;
        case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A':
            n = longs >= 2 ? PIECE(va_arg(args, long double)) : PIECE(va_arg(args, double)); break;
        case 's': {
            const char *text = va_arg(args, const char *);
            n = PIECE(text ? text : "(null)");
            if (text && n >= (int)sizeof piece && !star && spec_length == 2) { append(&out, &length, &capacity, text, strlen(text)); continue; }
            break;
        }
        case 'p': n = PIECE(va_arg(args, void *)); break;
        default: sp_raise_cls("ArgumentError", "invalid exception format");
        }
#undef PIECE
        if (n < 0) sp_raise_cls("ArgumentError", "invalid exception format");
        if (bytes && n >= (int)sizeof piece)
            sp_raise_cls("ArgumentError", "rb_sprintf field too long");
        if (n >= (int)sizeof piece) n = (int)sizeof piece - 1;
        append(&out, &length, &capacity, piece, (size_t)n);
    }
    if (bytes) *bytes = length;
    char *s = sp_str_alloc(length);
    memcpy(s, out, length + 1); free(out);
    return s;
}
VALUE rb_sprintf(const char *fmt, ...) {
    size_t bytes;
    va_list args;
    va_start(args, fmt);
    const char *s = format(fmt, args, &bytes);
    va_end(args);
    SP_GC_ROOT_STR(s);
    return rb_str_new(s, (long)bytes);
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
