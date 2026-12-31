#include <ruby.h>
#include <ruby/io.h>
#include <ruby/thread.h>
#include <stdlib.h>
#include <poll.h>
#include <errno.h>
#include <unistd.h>
static int active, violation;
static void *pause_native(void *data) {
    (void)data;
    for (volatile unsigned i = 0; i < 200000; i++) {}
    return NULL;
}
static VALUE serialized(VALUE self) {
    (void)self;
    if (__atomic_add_fetch(&active, 1, __ATOMIC_RELAXED) != 1) rb_raise(rb_eRuntimeError, "concurrent extension entry");
    pause_native(NULL);
    __atomic_sub_fetch(&active, 1, __ATOMIC_RELAXED);
    return INT2FIX(1);
}
static VALUE unlocked(VALUE self) {
    (void)self;
    rb_thread_call_without_gvl(pause_native, NULL, NULL, NULL);
    rb_gc_start();
    return INT2FIX(2);
}
static VALUE io_unlocked(VALUE self) {
    (void)self;rb_thread_call_without_gvl(pause_native,NULL,RUBY_UBF_IO,NULL);
    return INT2FIX(2);
}
static VALUE yield_again(VALUE self) {
    return rb_yield(serialized(self));
}
static void *reentered(void *data) {
    int *result = data;
    int state;
    VALUE value = rb_protect(yield_again, Qnil, &state);
    if (!state && FIXNUM_P(value)) *result = FIX2INT(value);
    return data;
}
static void *enter_ruby(void *data) {
    return rb_thread_call_with_gvl(reentered, data);
}
static VALUE reenter(VALUE self) {
    (void)self;
    int result = 0;
    void *ptr = rb_thread_call_without_gvl(enter_ruby, &result, NULL, NULL);
    return ptr == &result ? INT2FIX(result) : Qnil;
}
static VALUE callback(VALUE self) { (void)self; return rb_yield(INT2FIX(3)); }
static VALUE number(VALUE self, VALUE value) { (void)self; return LONG2NUM(NUM2LONG(value) + 1); }
static VALUE lookup(VALUE self, VALUE hash) { (void)self; return rb_hash_aref(hash, INT2NUM(1)); }
static VALUE step(VALUE self, VALUE object) { (void)self; return rb_funcall(object, rb_intern("step"), 0); }
static VALUE str_equal(VALUE self, VALUE a, VALUE b) { (void)self; return rb_str_equal(a, b); }
static VALUE copy(VALUE self, VALUE object) { (void)self; return rb_obj_dup(object); }
static VALUE wait_one(VALUE self, VALUE fd) { (void)self; return INT2FIX(rb_thread_fd_writable(NUM2INT(fd))); }
static VALUE string_callback(VALUE self) {
    (void)self;
    VALUE text = rb_str_new_cstr("arena");
    rb_gc();
    VALUE result = rb_yield(text);
    return rb_funcall(result, rb_intern("+"), 1, rb_funcall(text, rb_intern("length"), 0));
}
static VALUE protected_yield(VALUE unused) { (void)unused; return rb_yield(INT2FIX(1)); }
static VALUE protected_callback(VALUE self) {
    (void)self;
    int state = 0;
    rb_protect(protected_yield, Qnil, &state);
    if (!state) rb_raise(rb_eRuntimeError, "callback did not raise");
    VALUE saved = rb_errinfo();
    rb_yield(INT2FIX(2));
    VALUE result = saved == rb_errinfo() ? Qtrue : Qfalse;
    rb_set_errinfo(Qnil);
    return result;
}
static int waiting, interrupted;
static void *gvl_pause_native(void *data) {
    (void)data;
    poll(NULL, 0, 30);
    return NULL;
}
static void *io_wait_after_gvl_native(void *data) {
    __atomic_store_n(&waiting, 1, __ATOMIC_RELEASE);
    rb_thread_call_with_gvl(gvl_pause_native, data);
    pause_native(NULL);
    poll(NULL, 0, -1);
    return NULL;
}
static VALUE wait_io_after_gvl(VALUE self) {
    (void)self;
    rb_thread_call_without_gvl(io_wait_after_gvl_native, NULL, RUBY_UBF_IO, NULL);
    return Qnil;
}
static void *io_wait_native(void *data) {
    (void)data;__atomic_store_n(&waiting,1,__ATOMIC_RELEASE);
    poll(NULL,0,-1);return NULL;
}
static VALUE wait_io(VALUE self) {
    (void)self;rb_thread_call_without_gvl(io_wait_native,NULL,RUBY_UBF_IO,NULL);
    return Qnil;
}
static VALUE wait_process(VALUE self) {
    (void)self;rb_thread_call_without_gvl(io_wait_native,NULL,RUBY_UBF_PROCESS,NULL);
    return Qnil;
}
static VALUE wait_select(VALUE self) {
    (void)self;__atomic_store_n(&waiting,1,__ATOMIC_RELEASE);
    rb_thread_fd_select(0,NULL,NULL,NULL,NULL);
    return Qnil;
}
static void unblock(void *data) {
    (void)data;
    __atomic_store_n(&interrupted, 1, __ATOMIC_RELEASE);
}
static void *wait_native(void *data) {
    (void)data;
    __atomic_store_n(&waiting, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&interrupted, __ATOMIC_ACQUIRE)) {}
    return NULL;
}
static VALUE wait_interrupt(VALUE self) {
    (void)self;
    __atomic_store_n(&waiting, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&interrupted, 0, __ATOMIC_RELEASE);
    rb_thread_call_without_gvl(wait_native, NULL, unblock, NULL);
    return Qnil;
}
static int cleaned;
static void *identity(void *data) { return data; }
static VALUE deferred(VALUE self) {
    (void)self;
    int token;
    if (rb_nogvl(identity, &token, NULL, NULL, 0) != &token)
        rb_raise(rb_eRuntimeError, "lost native result");
    __atomic_store_n(&interrupted, 0, __ATOMIC_RELEASE);
    rb_nogvl(wait_native, NULL, unblock, NULL, RB_NOGVL_INTR_FAIL | RB_NOGVL_UBF_ASYNC_SAFE);
    cleaned = 1;
    rb_thread_call_without_gvl(identity, NULL, NULL, NULL);
    return Qnil;
}
static VALUE cleaned_p(VALUE self) { (void)self; return cleaned ? Qtrue : Qfalse; }
static VALUE waiting_p(VALUE self) {
    (void)self;
    return __atomic_load_n(&waiting, __ATOMIC_ACQUIRE) ? Qtrue : Qfalse;
}
static VALUE reset(VALUE self) {
    (void)self;
    __atomic_store_n(&waiting, 0, __ATOMIC_RELEASE);
    return Qnil;
}
static int marked, freed;
static void data_mark(void *data) {
    (void)data;
    __atomic_add_fetch(&marked, 1, __ATOMIC_RELAXED);
    if (__atomic_add_fetch(&active, 1, __ATOMIC_RELAXED) != 1) __atomic_store_n(&violation, 1, __ATOMIC_RELAXED);
    pause_native(NULL);
    __atomic_sub_fetch(&active, 1, __ATOMIC_RELAXED);
}
static void data_free(void *data) {
    __atomic_add_fetch(&freed, 1, __ATOMIC_RELAXED);
    if (__atomic_add_fetch(&active, 1, __ATOMIC_RELAXED) != 1) __atomic_store_n(&violation, 1, __ATOMIC_RELAXED);
    pause_native(NULL);
    free(data);
    __atomic_sub_fetch(&active, 1, __ATOMIC_RELAXED);
}
static const rb_data_type_t data_type = {
    "CxlData", {data_mark, data_free, NULL}, NULL, NULL, 0
};
static VALUE data_allocate(VALUE klass) {
    void *data = calloc(1, 1);
    if (!data) rb_raise(rb_eNoMemError, "allocation failed");
    return TypedData_Wrap_Struct(klass, &data_type, data);
}
static VALUE gc_callbacks(VALUE self) { (void)self; return __atomic_load_n(&marked, __ATOMIC_RELAXED) && __atomic_load_n(&freed, __ATOMIC_RELAXED) && !__atomic_load_n(&violation, __ATOMIC_RELAXED) ? Qtrue : Qfalse; }
static VALUE data_touch(VALUE self) { (void)self; return serialized(self); }
static VALUE held_class;
static VALUE hold_class(VALUE self, VALUE object) {
    (void)self;
    held_class = rb_obj_class(object);
    return Qnil;
}
static VALUE saved_class(VALUE self) { (void)self; return held_class; }
static VALUE pass(VALUE self, VALUE object) { (void)self; return object; }

static VALUE convert(VALUE self, VALUE object) { (void)self; return LONG2NUM(NUM2LONG(object)); }

static VALUE wait_readable(VALUE self, VALUE fd) {
    (void)self;
    struct timeval timeout = {2, 0};
    return rb_wait_for_single_fd(NUM2INT(fd), POLLIN, &timeout) == POLLIN ? Qtrue : Qfalse;
}
static VALUE wait_closed(VALUE self, VALUE fd) {
    (void)self;
    return rb_wait_for_single_fd(NUM2INT(fd), POLLIN, NULL) < 0 && errno == EBADF ? Qtrue : Qfalse;
}
static VALUE close_fd(VALUE self, VALUE fd) { (void)self; return INT2NUM(close(NUM2INT(fd))); }
void Init_cxl_sample(void) {
    VALUE klass = rb_define_class("CxlData", rb_cObject);
    rb_define_alloc_func(klass, data_allocate);
    rb_define_method(klass, "touch", data_touch, 0);
    VALUE module = rb_define_module("CxlSample");
    rb_global_variable(&held_class);
    rb_define_singleton_method(module, "hold_class", hold_class, 1);
    rb_define_singleton_method(module, "saved_class", saved_class, 0);
    rb_define_singleton_method(module, "pass", pass, 1);
    rb_define_singleton_method(module, "gc_callbacks", gc_callbacks, 0);
    rb_define_singleton_method(module, "protected_callback", protected_callback, 0);
    rb_define_singleton_method(module, "wait_interrupt", wait_interrupt, 0);
    rb_define_singleton_method(module, "wait_select", wait_select, 0);
    rb_define_singleton_method(module, "wait_io", wait_io, 0);
    rb_define_singleton_method(module, "wait_process", wait_process, 0);
    rb_define_singleton_method(module, "wait_io_after_gvl", wait_io_after_gvl, 0);
    rb_define_singleton_method(module, "deferred", deferred, 0);
    rb_define_singleton_method(module, "cleaned?", cleaned_p, 0);
    rb_define_singleton_method(module, "waiting?", waiting_p, 0);
    rb_define_singleton_method(module, "reset", reset, 0);
    rb_define_singleton_method(module, "wait_readable", wait_readable, 1);
    rb_define_singleton_method(module, "wait_closed", wait_closed, 1);
    rb_define_singleton_method(module, "close_fd", close_fd, 1);
    rb_define_singleton_method(module, "serialized", serialized, 0);
    rb_define_singleton_method(module, "reenter", reenter, 0);
    rb_define_singleton_method(module, "unlocked", unlocked, 0);
    rb_define_singleton_method(module, "io_unlocked", io_unlocked, 0);
    rb_define_singleton_method(module, "convert", convert, 1);
    rb_define_singleton_method(module, "callback", callback, 0);
    rb_define_singleton_method(module, "number", number, 1);
    rb_define_singleton_method(module, "lookup", lookup, 1);
    rb_define_singleton_method(module, "step", step, 1);
    rb_define_singleton_method(module, "str_equal", str_equal, 2);
    rb_define_singleton_method(module, "copy", copy, 1);
    rb_define_singleton_method(module, "wait_one", wait_one, 1);
    rb_define_singleton_method(module, "string_callback", string_callback, 0);
}
