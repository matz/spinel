#include <ruby.h>

static VALUE compare(VALUE self, VALUE left, VALUE right, VALUE limit) {
    const char *a = RSTRING_PTR(left), *b = RSTRING_PTR(right);
    size_t n = NUM2INT(limit);
    return rb_ary_new_from_args(6,
        INT2NUM(st_strcasecmp(a, b)), INT2NUM(st_strncasecmp(a, b, n)),
        INT2NUM(st_locale_insensitive_strcasecmp(a, b)),
        INT2NUM(st_locale_insensitive_strncasecmp(a, b, n)),
        INT2NUM(STRCASECMP(a, b)), INT2NUM(STRNCASECMP(a, b, n)));
}

void Init_casecmp(void) {
    VALUE mod = rb_define_module("AsciiCompare");
    rb_define_module_function(mod, "compare", compare, 3);
}
