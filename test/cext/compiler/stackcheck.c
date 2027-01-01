#include <ruby.h>

static VALUE has_room(VALUE self) {
    (void)self;
    return ruby_stack_check() ? Qfalse : Qtrue;
}

void Init_stackcheck(void) {
    rb_define_module_function(rb_define_module("StackCheck"), "has_room", has_room, 0);
}
