#include <ruby.h>

/* A protected body that hands its result out through a struct of the caller's
 * frame. */
typedef struct { VALUE source, made, seen; int leave; } work_t;
static void churn(VALUE source) {
    rb_gc_start();
    for (int i = 0; i < 200; i++) rb_str_plus(source, rb_str_new_cstr(" junk junk junk junk"));
}
static VALUE body(VALUE argument) {
    work_t *work = (work_t *)argument;
    work->made = rb_str_plus(work->source, rb_str_new_cstr(" made in the body"));
    if (work->leave) rb_raise(rb_eRuntimeError, "the body failed");
    return Qnil;
}
static VALUE cleanup(VALUE argument) {
    work_t *work = (work_t *)argument;
    churn(work->source);
    work->seen = rb_str_plus(work->made, rb_str_new_cstr(", seen by the cleanup"));
    return Qnil;
}
static VALUE body_and_cleanup(VALUE argument) { return rb_ensure(body, argument, cleanup, argument); }
static VALUE after_protect(VALUE self, VALUE source) {
    (void)self;
    work_t work = { source, Qnil, Qnil, 0 };
    int state = 0;
    rb_protect(body, (VALUE)&work, &state);
    if (state) rb_jump_tag(state);
    churn(source);
    return work.made;
}
static VALUE after_ensure(VALUE self, VALUE source) {
    (void)self;
    work_t work = { source, Qnil, Qnil, 0 };
    body_and_cleanup((VALUE)&work);
    return work.seen;
}
static VALUE after_raise(VALUE self, VALUE source) {
    (void)self;
    work_t work = { source, Qnil, Qnil, 1 };
    int state = 0;
    rb_protect(body_and_cleanup, (VALUE)&work, &state);
    if (!state) return Qnil;
    rb_set_errinfo(Qnil);
    churn(source);
    return rb_ary_new_from_args(2, work.made, work.seen);
}
static VALUE identity(VALUE data) { return data; }
static VALUE collect(VALUE unused) { (void)unused; rb_gc_start(); return Qnil; }
static VALUE opaque(VALUE self) {
    (void)self;
    VALUE memo[8] = {0};
    int state = 0;
    VALUE data = (VALUE)memo;
    VALUE first = rb_protect(identity, data, &state);
    VALUE second = rb_ensure(identity, data, collect, Qnil);
    return !state && first == data && second == data ? Qtrue : Qfalse;
}
void Init_keptpins(void) {
    VALUE m = rb_define_module("KeptPins");
    rb_define_singleton_method(m, "opaque", opaque, 0);
    rb_define_singleton_method(m, "after_protect", after_protect, 1);
    rb_define_singleton_method(m, "after_ensure", after_ensure, 1);
    rb_define_singleton_method(m, "after_raise", after_raise, 1);
}
