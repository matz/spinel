#include <ruby.h>

static VALUE iterate(VALUE self, VALUE list) { return rb_ary_each(list); }
static VALUE contains(VALUE self, VALUE list, VALUE item) { return rb_ary_includes(list, item); }
void Init_aryeach(void) {
    VALUE m = rb_define_module("AryEach");
    rb_define_module_function(m, "iterate", iterate, 1);
    rb_define_module_function(m, "contains", contains, 2);
}
