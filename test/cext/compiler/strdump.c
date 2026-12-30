#include <ruby.h>

static VALUE show(VALUE self, VALUE text) {
    return rb_str_inspect(text);
}
static VALUE dump(VALUE self, VALUE text) {
    return rb_str_dump(text);
}
void Init_strdump(void) {
    VALUE m = rb_define_module("StrDump");
    rb_define_module_function(m, "show", show, 1);
    rb_define_module_function(m, "dump", dump, 1);
}
