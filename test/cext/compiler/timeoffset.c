#include <ruby.h>

static VALUE offset(VALUE self, VALUE time) {
    return rb_time_utc_offset(time);
}
void Init_timeoffset(void) {
    rb_define_module_function(rb_define_module("TimeOffset"), "offset", offset, 1);
}
