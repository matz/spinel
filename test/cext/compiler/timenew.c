#include <ruby.h>

#include <limits.h>
#include <time.h>

static VALUE make(VALUE self, VALUE seconds, VALUE fraction, VALUE nano) {
    (void)self;
    time_t sec = (time_t)NUM2LL(seconds);
    long part = NUM2LONG(fraction);
    return RTEST(nano) ? rb_time_nano_new(sec, part) : rb_time_new(sec, part);
}
static VALUE zoned(VALUE self, VALUE zone) {
    (void)self;
    struct timespec ts = { .tv_sec = -3, .tv_nsec = 123456789 };
    int offset = NIL_P(zone) ? INT_MAX : zone == Qtrue ? INT_MAX - 1 : NUM2INT(zone);
    return rb_time_timespec_new(&ts, offset);
}
static VALUE current(VALUE self) {
    (void)self;
    struct timespec ts;
    rb_timespec_now(&ts);
    return rb_time_timespec_new(&ts, INT_MAX - 1);
}
void Init_timenew(void) {
    VALUE mod = rb_define_module("TimeNew");
    rb_define_module_function(mod, "make", make, 3);
    rb_define_module_function(mod, "zoned", zoned, 1);
    rb_define_module_function(mod, "current", current, 0);
}
