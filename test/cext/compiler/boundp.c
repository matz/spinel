#include <ruby.h>

static VALUE bound(VALUE self, VALUE klass, VALUE name) {
    ID id = SYM2ID(name);
    VALUE answers = rb_ary_new();
    for (int ex = 0; ex < 8; ex++) rb_ary_push(answers, rb_method_boundp(klass, id, ex) ? Qtrue : Qfalse);
    return answers;
}

void Init_boundp(void) {
    VALUE mod = rb_define_module("Bound");
    rb_define_module_function(mod, "query", bound, 2);
}
