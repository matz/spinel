#include <ruby.h>

static VALUE disable(VALUE self) { return rb_gc_disable(); }
static VALUE enable(VALUE self) { return rb_gc_enable(); }

void Init_gctoggle(void) {
    VALUE m = rb_define_module("GCToggle");
    rb_define_module_function(m, "disable", disable, 0);
    rb_define_module_function(m, "enable", enable, 0);
}
