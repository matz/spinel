#include <ruby.h>

#include <errno.h>

static VALUE make(VALUE self, VALUE msg) {
    return rb_syserr_new(ENOENT, NIL_P(msg) ? NULL : StringValueCStr(msg));
}
static VALUE make_str(VALUE self, VALUE msg) {
    return rb_syserr_new_str(EACCES, msg);
}
static VALUE fail_path(VALUE self, VALUE msg) {
    rb_syserr_fail(ENOENT, NIL_P(msg) ? NULL : StringValueCStr(msg));
}
static VALUE fail_str(VALUE self, VALUE msg) {
    rb_syserr_fail_str(EACCES, msg);
}
void Init_syserr(void) {
    VALUE m = rb_define_module("SysErrors");
    rb_define_module_function(m, "make", make, 1);
    rb_define_module_function(m, "make_str", make_str, 1);
    rb_define_module_function(m, "fail_path", fail_path, 1);
    rb_define_module_function(m, "fail_str", fail_str, 1);
}
