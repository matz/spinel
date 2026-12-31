#include <ruby.h>
#include <ruby/defines.h>
#include <ruby/encoding.h>

/* msgpack's shape: the bytes and the length of a String read together */
static VALUE getmem(VALUE self, VALUE text) {
    (void)self;
    const char *p;
    long n;
    RSTRING_GETMEM(text, p, n);
    return rb_ary_new_from_args(2, rb_str_new(p, n), LONG2NUM(n));
}

static VALUE substr(VALUE self, VALUE text, VALUE beg, VALUE len) {
    (void)self;
    return rb_str_substr(text, NUM2LONG(beg), NUM2LONG(len));
}

static VALUE replace(VALUE self, VALUE to, VALUE from) {
    (void)self;
    return rb_str_replace(to, from);
}

static VALUE dup_of(VALUE self, VALUE text) {
    (void)self;
    return rb_str_dup(text);
}

static VALUE static_utf8(VALUE self) {
    (void)self;
    VALUE out = rb_utf8_str_new_static("st\xc3\xa9", 4);
    rb_str_cat(out, "!", 1);
    return out;
}

static VALUE interned(VALUE self, VALUE text) {
    (void)self;
    return rb_enc_interned_str(RSTRING_PTR(text), RSTRING_LEN(text), rb_utf8_encoding());
}

static VALUE interned_binary(VALUE self, VALUE text) {
    (void)self;
    return rb_enc_interned_str(RSTRING_PTR(text), RSTRING_LEN(text), NULL);
}

static VALUE set_binary(VALUE self, VALUE text) {
    (void)self;
    ENCODING_SET(text, rb_ascii8bit_encindex());
    return INT2NUM(ENCODING_GET_INLINED(text) == rb_ascii8bit_encindex());
}

static VALUE ascii_flags(VALUE self, VALUE text) {
    return rb_ary_new_from_args(2, rb_enc_str_asciicompat_p(text) ? Qtrue : Qfalse,
        rb_enc_str_asciionly_p(text) ? Qtrue : Qfalse);
}
static VALUE ascii_only(VALUE self, VALUE text) {
    (void)self;
    rb_enc_str_coderange(text);
    return ENC_CODERANGE_ASCIIONLY(text) ? Qtrue : Qfalse;
}

static VALUE moved(VALUE self) {
    (void)self;
    int from[4] = {1, 2, 3, 4}, to[4];
    MEMCPY(to, from, int, 4);
    MEMMOVE(to + 1, to, int, 3);
    return rb_ary_new_from_args(4, INT2NUM(to[0]), INT2NUM(to[1]), INT2NUM(to[2]), INT2NUM(to[3]));
}

static VALUE enc_cat(VALUE self, VALUE to, VALUE bytes, VALUE binary) {
    (void)self;
    rb_encoding *enc = RTEST(binary) ? rb_ascii8bit_encoding() : rb_utf8_encoding();
    return rb_enc_str_buf_cat(to, RSTRING_PTR(bytes), RSTRING_LEN(bytes), enc);
}

void Init_string_copies(void) {
    VALUE mod = rb_define_module("Copies");
    rb_define_module_function(mod, "getmem", getmem, 1);
    rb_define_module_function(mod, "substr", substr, 3);
    rb_define_module_function(mod, "replace", replace, 2);
    rb_define_module_function(mod, "dup_of", dup_of, 1);
    rb_define_module_function(mod, "static_utf8", static_utf8, 0);
    rb_define_module_function(mod, "interned", interned, 1);
    rb_define_module_function(mod, "interned_binary", interned_binary, 1);
    rb_define_module_function(mod, "set_binary", set_binary, 1);
    rb_define_module_function(mod, "ascii_flags", ascii_flags, 1);
    rb_define_module_function(mod, "ascii_only", ascii_only, 1);
    rb_define_module_function(mod, "moved", moved, 0);
    rb_define_module_function(mod, "enc_cat", enc_cat, 3);
}
