#include <ruby.h>
typedef struct { VALUE kept; } Slot;
static Slot *target;
static VALUE into_target(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) {
    if (target) target->kept = rb_str_plus(item, rb_str_new_cstr("!"));
    return Qnil;
}
static VALUE keeper(VALUE self) {
    static int anchor;
    return rb_proc_new(into_target, (VALUE)&anchor);
}
/* a Slot on this stack stays the target while Ruby runs */
static VALUE await(VALUE self) {
    Slot slot = {Qnil};
    target = &slot;
    rb_yield(Qnil);
    target = NULL;
    rb_gc_start();
    return slot.kept;
}
void Init_rootsave(void) {
    VALUE m = rb_define_module("RootSave");
    rb_define_module_function(m, "keeper", keeper, 0);
    rb_define_module_function(m, "await", await, 0);
}
