#include <ruby.h>

typedef struct { VALUE source, made; int leave; } Work;
static VALUE body(RB_BLOCK_CALL_FUNC_ARGLIST(tag, argument)) {
    (void)tag; (void)argc; (void)argv; (void)blockarg;
    Work *work = (Work *)argument;
    work->made = rb_str_plus(work->source, rb_str_new_cstr(" under catch"));
    if (work->leave) rb_throw("catchpins", Qnil);
    return Qnil;
}
static VALUE run(VALUE self, VALUE source, VALUE leave) {
    (void)self;
    Work work = {source, Qnil, RTEST(leave)};
    rb_catch("catchpins", body, (VALUE)&work);
    rb_gc_start();
    for (int i = 0; i < 200; i++) rb_str_plus(source, rb_str_new_cstr(" temporary"));
    return work.made;
}
void Init_catchpins(void) {
    VALUE m = rb_define_module("CatchPins");
    rb_define_module_function(m, "run", run, 2);
}
