#include <ruby.h>

static VALUE parse(VALUE self, VALUE s, VALUE base, VALUE strict) {
    return rb_str_to_inum(s, NUM2INT(base), RTEST(strict));
}
static VALUE parse_cstr(VALUE self, VALUE s, VALUE base, VALUE strict) {
    return rb_cstr_to_inum(StringValueCStr(s), NUM2INT(base), RTEST(strict));
}
static VALUE legacy(VALUE self, VALUE s, VALUE base) {
    return rb_cstr2inum(StringValueCStr(s), NUM2INT(base));
}
void Init_inum(void) {
    VALUE m = rb_define_module("Inum");
    rb_define_module_function(m, "parse", parse, 3);
    rb_define_module_function(m, "parse_cstr", parse_cstr, 3);
    rb_define_module_function(m, "legacy", legacy, 2);
}
