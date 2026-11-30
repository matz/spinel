#include <ruby.h>
#include <ruby/util.h>
#include <string.h>

static VALUE twice(VALUE self, VALUE text) {
    (void)self;
    char *copy = strdup(StringValueCStr(text));
    char *again = ruby_strdup(copy);
    VALUE result = rb_str_new_cstr(copy);
    rb_str_cat_cstr(result, again);
    xfree(again);
    xfree(copy);
    return result;
}

void Init_util_strdup(void) {
    VALUE m = rb_define_module("CextUtilStrdup");
    rb_define_module_function(m, "twice", twice, 1);
}
