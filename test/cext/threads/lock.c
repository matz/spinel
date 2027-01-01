#include "sp_cext.h"
#include <pthread.h>
#include <assert.h>
#include <ruby.h>
#include <ruby/thread.h>
#include <stdlib.h>
/* This unit tests CXL without booting the scheduler. Scheduler/GC integration
 * is exercised separately by compiled Ruby extension tests. */
void sp_native_enter(void) {}
void sp_native_leave(void) {}
int sp_native_callback_enter(void) { return 1; }
void sp_native_callback_leave(int depth) { assert(depth == 1); }
static void *registered;
static int pending_restore, unblocked_calls;
static void unblock(void *p) { (void)p; unblocked_calls++; }
int sp_cext_native_register(void (*f)(void *), void *p, int repeat) {
    assert(!registered && f == unblock && !repeat);
    registered = p;
    return 1;
}
int sp_cext_native_restore(void (*f)(void *), void *p, int repeat) {
    assert(!registered && f == unblock && !repeat);
    registered = p;
    return !pending_restore;
}
/* I/O and Ruby error paths belong to the integration fixture. */
VALUE rb_eArgError, rb_eNoMemError, rb_eRuntimeError;
void rb_raise(VALUE klass, const char *format, ...) { (void)klass; (void)format; abort(); }
void *sp_cext_allocv(volatile VALUE *handle, size_t size, size_t count) {
    (void)handle; (void)size; (void)count; abort();
}
void sp_cext_native_unregister(void) { registered = NULL; }
void sp_fiber_fire_inject_if_pending(void) {}
void sp_stack_ask(size_t frames) { (void)frames; }
static void *locked(void *data) {
    assert(!registered && sp_cext_lock_depth() == 2);
    return data;
}
static void *unlocked(void *data) {
    assert(registered == data && sp_cext_lock_depth() == 0);
    void *result = rb_thread_call_with_gvl(locked, data);
    assert(registered == data && sp_cext_lock_depth() == 0);
    return result;
}
static int total;
static void *run(void *unused) {
    (void)unused;
    for (int i = 0; i < 10000; i++) {
        sp_cext_lock(); sp_cext_lock();
        assert(sp_cext_lock_depth() == 2);
        total++;
        unsigned depth = sp_cext_lock_suspend();
        assert(depth == 2 && sp_cext_lock_depth() == 0);
        sp_cext_lock_resume(depth);
        assert(sp_cext_lock_depth() == 2);
        sp_cext_unlock(); sp_cext_unlock();
    }
    return NULL;
}
int main(void) {
    sp_cext_lock(); sp_cext_lock();
    assert(rb_thread_call_without_gvl(unlocked, &total, unblock, &total) == &total);
    assert(unblocked_calls == 0);
    pending_restore = 1;
    assert(rb_thread_call_without_gvl(unlocked, &total, unblock, &total) == &total);
    assert(unblocked_calls == 1);
    pending_restore = 0;
    assert(sp_cext_lock_depth() == 2);
    sp_cext_unlock(); sp_cext_unlock();
    pthread_t workers[4];
    for (int i = 0; i < 4; i++) assert(!pthread_create(&workers[i], NULL, run, NULL));
    for (int i = 0; i < 4; i++) assert(!pthread_join(workers[i], NULL));
    assert(total == 40000);
    assert(sp_cext_lock_depth() == 0);
}
