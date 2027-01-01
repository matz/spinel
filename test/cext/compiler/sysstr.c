#include <ruby.h>

#include <errno.h>

static VALUE fail_str(VALUE self, VALUE message) {
    errno = EACCES;
    rb_sys_fail_str(message);
    return Qnil;
}

void Init_sysstr(void) {
    VALUE mod = rb_define_module("SysStr");
    rb_define_module_function(mod, "fail_str", fail_str, 1);
}
