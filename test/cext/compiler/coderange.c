#include <ruby.h>

#include <ruby/encoding.h>

static VALUE clean(VALUE self, VALUE text) {
    (void)self;
    int calls = 0;
    int result = ENC_CODERANGE_CLEAN_P((++calls, rb_enc_str_coderange(text)));
    return rb_ary_new_from_args(2, result ? Qtrue : Qfalse, INT2FIX(calls));
}

static VALUE ranges(VALUE self) {
    (void)self;
    return rb_ary_new_from_args(4,
        RB_ENC_CODERANGE_CLEAN_P(RUBY_ENC_CODERANGE_UNKNOWN) ? Qtrue : Qfalse,
        RB_ENC_CODERANGE_CLEAN_P(RUBY_ENC_CODERANGE_7BIT) ? Qtrue : Qfalse,
        RB_ENC_CODERANGE_CLEAN_P(RUBY_ENC_CODERANGE_VALID) ? Qtrue : Qfalse,
        RB_ENC_CODERANGE_CLEAN_P(RUBY_ENC_CODERANGE_BROKEN) ? Qtrue : Qfalse);
}

static VALUE cached(VALUE self, VALUE text) {
    (void)self;
    return RB_ENC_CODERANGE(text) == ENC_CODERANGE(text) ? Qtrue : Qfalse;
}

static VALUE encoding(VALUE self) {
    (void)self;
    VALUE text = rb_str_new_cstr("ok");
    RB_ENCODING_SET(text, rb_utf8_encindex());
    return rb_ary_new_from_args(2, RB_ENCODING_GET(text) == rb_utf8_encindex() ? Qtrue : Qfalse,
                                RB_ENCODING_GET_INLINED(text) == rb_utf8_encindex() ? Qtrue : Qfalse);
}

void Init_coderange(void) {
    VALUE mod = rb_define_module("CodeRange");
    rb_define_module_function(mod, "encoding", encoding, 0);
    rb_define_module_function(mod, "clean", clean, 1);
    rb_define_module_function(mod, "ranges", ranges, 0);
    rb_define_module_function(mod, "cached", cached, 1);
}
