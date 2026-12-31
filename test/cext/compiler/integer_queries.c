/* The Integer functions msgpack writes a Bignum with. */
#include <ruby.h>

static VALUE size_of(VALUE self, VALUE v) {
    int leading;
    size_t bytes = rb_absint_size(v, &leading);
    return rb_ary_new_from_args(3, SIZET2NUM(bytes), INT2FIX(leading), RBIGNUM_POSITIVE_P(v) ? Qtrue : Qfalse);
}
static VALUE words(VALUE self, VALUE v, VALUE width) {
    size_t unused = 0, bits = NUM2SIZET(width);
    size_t n = rb_absint_numwords(v, bits, &unused);
    if (n == (size_t)-1)
        return rb_ary_new_from_args(2, Qnil, rb_absint_numwords(v, bits, NULL) == (size_t)-1 ? Qtrue : Qfalse);
    return rb_ary_new_from_args(3, SIZET2NUM(n), SIZET2NUM(unused), SIZET2NUM(rb_absint_numwords(v, bits, NULL)));
}
static VALUE to_ll(VALUE self, VALUE v) { return LL2NUM(rb_big2ll(v)); }
static VALUE to_ull(VALUE self, VALUE v) { return ULL2NUM(rb_big2ull(v)); }
/* the argument is evaluated once */
static VALUE integer_p(VALUE self) { return RB_INTEGER_TYPE_P(rb_yield(Qnil)) ? Qtrue : Qfalse; }
static VALUE float_p(VALUE self) { return RB_FLOAT_TYPE_P(rb_yield(Qnil)) ? Qtrue : Qfalse; }
#ifndef RB_INTEGER_TYPE_P
#error "extensions ask for it with #ifdef"
#endif

void Init_integer_queries(void) {
    VALUE m = rb_define_module("IntegerQueries");
    rb_define_module_function(m, "size_of", size_of, 1);
    rb_define_module_function(m, "words", words, 2);
    rb_define_module_function(m, "to_ll", to_ll, 1);
    rb_define_module_function(m, "to_ull", to_ull, 1);
    rb_define_module_function(m, "float?", float_p, 0);
    rb_define_module_function(m, "integer?", integer_p, 0);
}
