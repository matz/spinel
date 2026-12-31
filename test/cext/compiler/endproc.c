#include <ruby.h>

static void report(VALUE text) {
    rb_funcall(rb_eval_string("$stdout"), rb_intern("puts"), 1, text);
}

static VALUE later(VALUE self, VALUE text) {
    (void)self;
    rb_set_end_proc(report, rb_str_plus(rb_str_new_cstr("saved "), text));
    return Qnil;
}

void Init_endproc(void) {
    rb_set_end_proc(report, rb_str_new_cstr("init"));
    rb_define_module_function(rb_define_module("EndProc"), "later", later, 1);
}
