#include <ruby.h>

#include <ruby/re.h>

static VALUE compile(VALUE self, VALUE source, VALUE flags) {
    (void)self;
    return NIL_P(flags) ? rb_reg_regcomp(source) : rb_reg_new_str(source, NUM2INT(flags));
}
static VALUE options(VALUE self, VALUE re) {
    (void)self;
    return INT2NUM(rb_reg_options(re));
}
static VALUE quote(VALUE self, VALUE source) {
    (void)self;
    return rb_reg_quote(source);
}
void Init_regflags(void) {
    VALUE m = rb_define_module("RegFlags");
    rb_define_module_function(m, "compile", compile, 2);
    rb_define_module_function(m, "options", options, 1);
    rb_define_module_function(m, "quote", quote, 1);
}
