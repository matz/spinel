#include <ruby.h>

#include <ruby/io.h>

static VALUE check(VALUE self, VALUE descriptor, VALUE opened) {
    rb_io_t io = {0};
    rb_io_t *fp = NULL;
    if (!NIL_P(descriptor)) {
        io.fd = NUM2INT(descriptor);
        fp = &io;
    }
    if (RTEST(opened)) rb_io_check_closed(fp);
    else rb_io_check_initialized(fp);
    return Qtrue;
}

void Init_streamcheck(void) {
    VALUE m = rb_define_module("StreamCheck");
    rb_define_module_function(m, "check", check, 2);
}
