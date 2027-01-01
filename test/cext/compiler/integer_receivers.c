#include <ruby.h>

/* methods C defines on Integer, called with a Bignum for self */
static VALUE digits(int argc, VALUE *argv, VALUE self) {
    VALUE text = rb_funcall(self, rb_intern("to_s"), 0);
    if (argc) rb_str_cat(text, RSTRING_PTR(argv[0]), RSTRING_LEN(argv[0]));
    return text;
}
static VALUE big_p(VALUE self) { return RB_TYPE_P(self, T_BIGNUM) ? Qtrue : Qfalse; }
static VALUE pair(VALUE self, VALUE other) { return rb_ary_new_from_args(2, self, other); }
void Init_integer_receivers(void) {
    rb_define_method(rb_cInteger, "digit_text", digits, -1);
    rb_define_method(rb_cInteger, "big?", big_p, 0);
    rb_define_method(rb_cInteger, "pair", pair, 1);
    rb_define_method(rb_cString, "big?", big_p, 0);
}
