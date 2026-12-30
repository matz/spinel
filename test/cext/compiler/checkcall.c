#include <ruby.h>

static VALUE check(VALUE self, VALUE obj, VALUE name, VALUE arg) {
    VALUE result = rb_check_funcall(obj, SYM2ID(name), 1, &arg);
    return result == Qundef ? ID2SYM(rb_intern("missing")) : result;
}

static VALUE plain(VALUE self, VALUE obj, VALUE name) {
    VALUE result = rb_check_funcall(obj, SYM2ID(name), 0, NULL);
    return result == Qundef ? ID2SYM(rb_intern("missing")) : result;
}

static VALUE proc_of(VALUE self, VALUE obj) {
    VALUE result = rb_check_funcall(obj, rb_intern("to_proc"), 0, NULL);
    return result == Qundef ? ID2SYM(rb_intern("missing")) : result;
}

static VALUE forward(int argc, VALUE *argv, VALUE self) {
    if (!argc) rb_raise(rb_eArgError, "missing receiver");
    VALUE result = rb_check_funcall(argv[0], rb_intern("combine"), argc - 1, argv + 1);
    return result == Qundef ? Qfalse : result;
}

static VALUE twice(RB_BLOCK_CALL_FUNC_ARGLIST(item, data)) { return rb_funcall(item, rb_intern("*"), 1, INT2FIX(2)); }

static VALUE ask(VALUE self, VALUE obj, VALUE name) {
    return rb_block_call(obj, rb_intern("respond_to?"), 1, &name, twice, Qnil);
}

void Init_checkcall(void) {
    VALUE mod = rb_define_module("CheckCall");
    rb_define_module_function(mod, "check", check, 3);
    rb_define_module_function(mod, "plain", plain, 2);
    rb_define_module_function(mod, "proc_of", proc_of, 1);
    rb_define_module_function(mod, "forward", forward, -1);
    rb_define_module_function(mod, "ask", ask, 2);
}
