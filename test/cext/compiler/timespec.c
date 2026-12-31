#include <ruby.h>

static VALUE spec(VALUE self, VALUE v) {
    struct timespec t = rb_time_timespec(v);
    return rb_ary_new3(2, LONG2NUM(t.tv_sec), LONG2NUM(t.tv_nsec));
}
static VALUE duration(VALUE self, VALUE v) {
    struct timespec t = rb_time_timespec_interval(v);
    return rb_ary_new3(2, LONG2NUM(t.tv_sec), LONG2NUM(t.tv_nsec));
}
static VALUE timeval_of(VALUE self, VALUE v) {
    struct timeval t = rb_time_timeval(v);
    return rb_ary_new3(2, LONG2NUM(t.tv_sec), LONG2NUM(t.tv_usec));
}
static VALUE interval(VALUE self, VALUE v) {
    struct timeval t = rb_time_interval(v);
    return rb_ary_new3(2, LONG2NUM(t.tv_sec), LONG2NUM(t.tv_usec));
}
void Init_timespec(void) {
    VALUE m = rb_define_module("TimeParts");
    rb_define_module_function(m, "spec", spec, 1);
    rb_define_module_function(m, "duration", duration, 1);
    rb_define_module_function(m, "timeval", timeval_of, 1);
    rb_define_module_function(m, "interval", interval, 1);
}
