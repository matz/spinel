#include <ruby.h>

static VALUE roundtrip(VALUE self, VALUE sym) {
    (void)self;
    return rb_ary_new_from_args(4, ID2SYM('*'), ID2SYM(SYM2ID(sym)),
        rb_intern("+") == '+' ? Qtrue : Qfalse, SYM2ID(sym) == '/' ? Qtrue : Qfalse);
}
static VALUE symbols(VALUE self) {
    (void)self;
    return rb_ary_new_from_args(13, ID2SYM('+'), ID2SYM('-'), ID2SYM('*'), ID2SYM('/'),
        ID2SYM('%'), ID2SYM('<'), ID2SYM('>'), ID2SYM('!'), ID2SYM('~'), ID2SYM('^'),
        ID2SYM('&'), ID2SYM('|'), ID2SYM('`'));
}
static VALUE add(VALUE self, VALUE a, VALUE b) {
    (void)self;
    return rb_funcall(a, '\x2b', 1, b);
}
static VALUE subtract(VALUE self, VALUE a, VALUE b) {
    (void)self;
    return rb_funcallv(a, '\055', 1, &b);
}
void Init_opids(void) {
    VALUE mod = rb_define_module("OpIds");
    rb_define_const(mod, "STAR", ID2SYM('*'));
    rb_define_singleton_method(mod, "symbols", symbols, 0);
    rb_define_singleton_method(mod, "roundtrip", roundtrip, 1);
    rb_define_singleton_method(mod, "add", add, 2);
    rb_define_singleton_method(mod, "subtract", subtract, 2);
}
