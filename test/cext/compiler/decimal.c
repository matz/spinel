#include <ruby.h>

#include <ruby/util.h>

static VALUE parse(VALUE self, VALUE text) {
    const char *s = StringValueCStr(text);
    char *end;
    double value = ruby_strtod(s, &end);
    char *plain_end;
    double plain = strtod(s, &plain_end);
    return rb_ary_new_from_args(5, DBL2NUM(value), rb_str_new_cstr(end), DBL2NUM(plain),
        LONG2NUM(plain_end - s), DBL2NUM(ruby_strtod(s, NULL)));
}

void Init_decimal(void) {
    VALUE m = rb_define_module("DecimalReader");
    rb_define_module_function(m, "parse", parse, 1);
}
