/* Opted-in compiler bridge. The retained recorder objects are linked again;
 * deterministic Init registrations bind the same zero-based function slots. */
#ifdef SP_CEXT
#if defined(__APPLE__) && !defined(_DARWIN_UNLIMITED_SELECT)
#define _DARWIN_UNLIMITED_SELECT
#endif
#include "sp_cext.h"
#include "sp_exc.h"
#include "sp_sched.h"
#include <poll.h>
#include <sys/select.h>
#include <errno.h>
#include "sp_string.h"
#include "sp_str.h"
#include "sp_enum.h"
#include "sp_io.h"
#include <ruby/io.h>
#include "sp_hash.h"
#include "sp_str.h"
#include "sp_sym_names.h"
#include <ruby/encoding.h>
#include <ruby/io.h>
#include <errno.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <limits.h>
#include <math.h>
#include "sp_setjmp.h"
#include "sp_exc_ctx.h"
#include "sp_fiber.h"
_Static_assert(RB_WAITFD_IN == POLLIN && RB_WAITFD_PRI == POLLPRI && RB_WAITFD_OUT == POLLOUT,
               "ruby/io.h's events are poll's");
void sp_exc_arm(jmp_buf);
void sp_exc_disarm(void);
const char *sp_exc_cur_cls(void);
const char *sp_exc_cur_msg(void);
void *sp_exc_cur_obj(void);
void sp_fiber_reraise(const char *, const char *, void *);
/* The nonlocal exit that reached a C frame's sp_exc_arm: taken before the
 * frame is disarmed, and passed on once the frame has put its state back. A
 * throw or break unwinding through C resumes; a raise is raised again. */
typedef struct { int unwind; const char *cls, *msg; void *obj; } CextExit;
static CextExit cext_exit_take(void) {
    CextExit e;
    e.unwind = sp_cext_unwinding();
    e.cls = sp_exc_cur_cls(); e.msg = sp_exc_cur_msg();
    e.obj = sp_exc_cur_obj();
    return e;
}
static void cext_exit_resume(CextExit e) __attribute__((noreturn));
static void cext_exit_resume(CextExit e) {
    if (e.unwind) sp_cext_resume_unwind();
    else sp_fiber_reraise(e.cls, e.msg, e.obj);
    abort();
}
extern void (*sp_user_init_copy_hook_lib)(sp_RbVal, sp_RbVal, int);
extern int (*sp_poly_is_a_hook_lib)(sp_RbVal, sp_Class);
#define SP_CEXT_DEFINE(var, name, module) VALUE var;
SP_CEXT_BUILTINS(SP_CEXT_DEFINE)
#undef SP_CEXT_DEFINE
sp_RbVal (*sp_cext_class_lookup_fn)(const char *);
const char *(*sp_cext_mod_name_fn)(sp_Class);
void *(*sp_cext_object_alloc_fn)(int);
void *(*sp_cext_class_alloc_fn)(int);
sp_Class (*sp_cext_superclass_fn)(sp_Class);
sp_PolyArray *(*sp_cext_ancestors_fn)(sp_Class);
static sp_cext_extension *binding;
static size_t next_function, next_constant, next_anonymous;
/* Volatile journal fields survive longjmp; each nested Init owns only its
 * newly registered constant addresses, not the process-wide root registry. */
typedef struct { VALUE **addresses; size_t count; } InitRoots;
static volatile InitRoots *init_roots;
#define current_block (sp_cext_current_frame.block)

extern sp_RbVal sp_poly_str_mod(sp_RbVal, sp_RbVal);
enum { CEXT_OBJECT_TO_INT = -1, CEXT_HASH_GET = -2, CEXT_STR_FORMAT = -3 };

/* Raise SystemStackError ahead of taking or suspending the extension lock: a
 * full handler stack, or a C stack with no room left, raises here while the
 * frames below still hold the lock as they expect to. */
static void cext_check_room(void) {
    sp_exc_check_room();
    if (SP_UNLIKELY(sp_stack_headroom_low())) sp_stack_too_deep();
}

/* Ruby may yield or raise while the extension lock is suspended. Restore the
 * complete recursive depth before propagating either kind of nonlocal exit. */
static sp_RbVal call_ruby_unlocked(int kind, const char *key, sp_RbVal receiver,
                                 int argc, const sp_RbVal *args, sp_Proc *block,
                                 sp_int *raw) {
#ifdef SP_THREADS
    cext_check_room();
    unsigned depth = sp_cext_lock_suspend();
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots = roots;
        sp_cext_lock_resume(depth);
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
#endif
    sp_RbVal result;
    if (kind == CEXT_OBJECT_TO_INT) {
        result = sp_box_int(sp_cext_object_to_int(receiver));
    } else if (kind == CEXT_HASH_GET) {
        result = sp_cext_hash_get(receiver, args[0]);
    } else if (kind == CEXT_STR_FORMAT) {
        result = sp_poly_str_mod(receiver, args[0]);
    } else if (raw) {
        _sp_proc_poly_ret = sp_box_nil();
        if(argc && _sp_proc_poly_args[argc-1].tag==SP_TAG_OBJ)
            sp_cext_yield_last(block,_sp_proc_poly_args[argc-1].cls_id);
        sp_proc_call(block, argc, raw);
        result = _sp_proc_poly_ret;
    } else {
        result = sp_cext_dispatch_fn(kind, key, receiver, argc, args, block);
    }
#ifdef SP_THREADS
    SP_GC_ROOT_RBVAL(result);
    sp_exc_disarm(); sp_cext_lock_resume(depth);
#endif
    return result;
}

extern void sp_sig_after_wait(void);
extern void sp_fiber_fire_inject_if_pending(void);

static double wait_now(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (double)now.tv_sec+(double)now.tv_nsec/1000000000.0;
}
/* poll(2) on macOS reports priority for ordinary pipe data and misses
 * out-of-band data, so a priority wait uses select(2) there, on three sets
 * its caller made: a signal may end the wait, so none are allocated in it. */
#ifdef __APPLE__
static size_t select_words(int fd) { return (size_t)fd/32+1; }
#endif
static int poll_one(struct pollfd *entry,int ms,int32_t *sets) {
#ifdef __APPLE__
    if(sets) {
        static const short kinds[]={POLLIN,POLLOUT,POLLPRI};
        size_t words=select_words(entry->fd),word=words-1;
        int32_t bit=(int32_t)((uint32_t)1<<((unsigned)entry->fd%32));
        memset(sets,0,3*words*sizeof(*sets));
        for(int i=0;i<3;i++)if(entry->events&kinds[i])sets[(size_t)i*words+word]=bit;
        struct timeval limit={ms/1000,ms%1000*1000};
        int n=select(entry->fd+1,(fd_set *)sets,(fd_set *)(sets+words),(fd_set *)(sets+2*words),ms<0 ? NULL : &limit);
        entry->revents=0;
        if(n>0)for(int i=0;i<3;i++)if(sets[(size_t)i*words+word]&bit)entry->revents|=kinds[i];
        return n;
    }
#else
    (void)sets;
#endif
    return poll(entry,1,ms);
}
static int wait_one(int fd,int events,const struct timeval *timeout,int32_t *sets) {
    struct pollfd entry={.fd=fd,.events=(short)events};
    double deadline=timeout ? wait_now()+timeout->tv_sec+timeout->tv_usec/1000000.0 : -1;
    for(;;) {
        sp_sig_after_wait();
        sp_fiber_fire_inject_if_pending();
        int n=poll_one(&entry,0,sets);
        if(n>0)break;
        if(n<0 && errno!=EINTR)return -1;
        double left=timeout ? deadline-wait_now() : -1;
        if(timeout && left<=0)return 0;
#ifdef SP_THREADS
        /* The scheduler watches reads and writes, and a close can drop the registration without a wake. Recheck periodically. */
        double slice=(events&~(POLLIN|POLLOUT)) ? 0.05 : 1.0;
        if(left<0 || left>slice)left=slice;
        if(events&(POLLIN|POLLOUT))sp_sched_wait_io_timeout(fd,(short)(events&(POLLIN|POLLOUT)),left);
        else sp_sched_sleep(left);
#else
        int ms=left<0 ? -1 : left>86400 ? 86400000 : (int)(left*1000)+1;
        n=SP_SIG_BLOCKING(poll_one(&entry,ms,sets));
        if(n<0 && errno!=EINTR)return -1;
#endif
    }
    if(entry.revents&POLLNVAL) { errno=EBADF;return -1; }
    int ready=0;
    if(entry.revents&(POLLIN|POLLRDNORM|POLLRDBAND|POLLHUP|POLLERR))ready|=POLLIN;
    if(entry.revents&(POLLOUT|POLLWRNORM|POLLWRBAND|POLLERR))ready|=POLLOUT;
#ifdef __APPLE__
    /* (a closed reader hangs up the writer with POLLHUP alone) */
    if(entry.revents&POLLHUP)ready|=events&POLLOUT;
#endif
    if(entry.revents&POLLPRI)ready|=POLLPRI;
    return ready;
}
int rb_wait_for_single_fd(int fd,int events,struct timeval *timeout) {
    if(fd<0) { errno=EBADF;return -1; }
    if(timeout && (timeout->tv_sec<0 || timeout->tv_usec<0 || timeout->tv_usec>=1000000)) { errno=EINVAL;return -1; }
    cext_check_room();
    int32_t *sets=NULL;
#ifdef __APPLE__
    if(events&POLLPRI && !(sets=malloc(3*select_words(fd)*sizeof(*sets)))) { errno=ENOMEM;return -1; }
#endif
    unsigned depth=sp_cext_lock_suspend();
    const int roots=sp_gc_nroots;
    jmp_buf frame;
    if(setjmp(frame)!=0) {
        CextExit left=cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots=roots;
        free(sets);
        sp_cext_lock_resume(depth);
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    int result=wait_one(fd,events,timeout,sets);
    int error=errno;
    sp_exc_disarm(); free(sets); sp_cext_lock_resume(depth);
    if(result<0)errno=error;
    return result;
}
int rb_thread_wait_fd(int fd) { return rb_wait_for_single_fd(fd,POLLIN,NULL); }
int rb_thread_fd_writable(int fd) { return rb_wait_for_single_fd(fd,POLLOUT,NULL); }

static const char *class_name(VALUE v) {
    sp_RbVal r = sp_cext_rbval(v);
    if (r.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", "class or module expected");
    if (r.cls_id == SP_CLASS_BY_NAME) return r.v.s;
    if (r.cls_id < 0 && sp_builtin_class_to_s(r.v.i)[0]) return sp_builtin_class_to_s(r.v.i);
    if (sp_obj_cls_name_fn) return sp_obj_cls_name_fn((int)r.v.i);
    sp_raise_cls("TypeError", "unknown C extension class");
}
void rb_timespec_now(struct timespec *ts) {
    if (clock_gettime(CLOCK_REALTIME, ts)) rb_sys_fail("clock_gettime");
}
VALUE rb_time_new(time_t sec, long usec) {
    return sp_cext_value(sp_box_timev(sp_timev_add_units(sp_timev_at_int(sec), usec, 1000)));
}
VALUE rb_time_nano_new(time_t sec, long nsec) {
    return sp_cext_value(sp_box_timev(sp_timev_add_units(sp_timev_at_int(sec), nsec, 1)));
}
VALUE rb_time_timespec_new(const struct timespec *ts, int offset) {
    sp_Time t = sp_timev_add_units(sp_timev_at_int(ts->tv_sec), ts->tv_nsec, 1);
    if (offset == INT_MAX - 1) t = sp_timev_utc(t);
    else if (offset != INT_MAX) t = sp_timev_getlocal_off(t, offset);
    return sp_cext_value(sp_box_timev(t));
}

VALUE rb_obj_class(VALUE object) {
    return sp_cext_value(sp_cext_object_class(sp_cext_rbval(object)));
}
VALUE rb_class_real(VALUE klass) {
    sp_RbVal value=sp_cext_rbval(klass);
    /* CRuby skips singleton classes. A modeled class/module singleton's
     * real ancestor is Class/Module, not the attached object's class name. */
    if(value.tag==SP_TAG_CLASS && sp_sclass_id_p(value.cls_id)) {
        sp_Class attached={sp_sclass_base_id(value.cls_id),NULL};
        return sp_class_is_module_fn && sp_class_is_module_fn(attached) ? rb_cModule : rb_cClass;
    }
    return klass;
}
const char *rb_class2name(VALUE klass) {
    return class_name(rb_class_real(klass));
}
VALUE rb_mod_name(VALUE klass) {
    sp_RbVal value=sp_cext_rbval(klass);
    if(value.tag!=SP_TAG_CLASS) rb_raise(rb_eTypeError,"class or module expected");
    if(!sp_cext_mod_name_fn) sp_raise_cls("RuntimeError","C extension class name hook is missing");
    return sp_cext_value(sp_box_nullable_str_new(sp_cext_mod_name_fn(sp_unbox_class(value))));
}
static sp_RbVal find_class(const char *name) {
    if (!sp_cext_class_lookup_fn) sp_raise_cls("RuntimeError", "C extension class hook is missing");
    return sp_cext_class_lookup_fn(name);
}
sp_RbVal sp_cext_class_lookup(const char *name) {
    sp_RbVal klass = find_class(name);
    if (klass.tag == SP_TAG_NIL) sp_raise_cls("NameError", "unknown C extension class");
    return klass;
}
static VALUE lookup(const char *name) { return sp_cext_value(sp_cext_class_lookup(name)); }
/* Paths the running Init has defined, so rb_const_defined answers as the
 * recorder did: from the extension's own definitions and the builtins it
 * knows, never from the program's Ruby state. */
typedef struct {
    char *path;
    long slot;
    sp_cext_extension *owner;
} InitPath;
static InitPath *init_paths;
static size_t init_path_count, init_path_cap;
static char *qualified(VALUE outer, const char *name) {
    const char *parent = class_name(outer);
    size_t len = strlen(parent) + strlen(name) + 3;
    char *full = malloc(len); if (!full) rb_raise(rb_eNoMemError, "class name allocation failed");
    if (!strcmp(parent, "Object")) snprintf(full, len, "%s", name);
    else snprintf(full, len, "%s::%s", parent, name);
    return full;
}
static void init_path(const char *path, long slot) {
    if (!binding) return;
    char *copy = strdup(path);
    if (!copy) rb_raise(rb_eNoMemError, "C extension Init path allocation failed");
    if (init_path_count == init_path_cap) {
        size_t ncap = init_path_cap ? init_path_cap * 2 : 16;
        if (ncap < init_path_cap || ncap > SIZE_MAX / sizeof(*init_paths)) {
            free(copy);
            rb_raise(rb_eNoMemError, "C extension Init path allocation failed");
        }
        InitPath *next = realloc(init_paths, ncap * sizeof(*init_paths));
        if (!next) { free(copy); rb_raise(rb_eNoMemError, "C extension Init path allocation failed"); }
        init_paths = next;
        init_path_cap = ncap;
    }
    init_paths[init_path_count++] = (InitPath){ copy, slot, binding };
}
static VALUE define_path(const char *full) { init_path(full, -1); return lookup(full); }
static VALUE define_under(VALUE outer, const char *name) {
    char *full = qualified(outer, name);
    VALUE v = define_path(full); free(full); return v;
}
VALUE rb_define_class(const char *name, VALUE superclass) { (void)superclass; return define_path(name); }
VALUE rb_define_class_under(VALUE outer, const char *name, VALUE superclass) { (void)superclass; return define_under(outer,name); }
VALUE rb_define_module(const char *name) { return define_path(name); }
VALUE rb_define_module_under(VALUE outer, const char *name) { return define_under(outer,name); }
/* Class.new in Init is the class the recorder named for it, in creation
 * order (tools/cext/recorder.c rb_class_new) */
VALUE rb_class_new(VALUE superclass) {
    (void)superclass;
    if (!binding || !binding->name) rb_raise(rb_eNotImpError, "Class.new in a C extension outside its Init is not supported");
    char name[256];
    snprintf(name, sizeof name, "SpinelCextAnonymous_%s_%zu", binding->name, next_anonymous++);
    return define_path(name);
}
/* the Struct classes Init defined and how many members each has, which rb_struct_new takes */
typedef struct StructClass { VALUE klass; int members; struct StructClass *next; } StructClass;
static StructClass *struct_classes;
VALUE rb_struct_define(const char *name, ...) {
    if (name) rb_raise(rb_eNotImpError, "a named Struct under Struct:: is not supported");
    StructClass *s = malloc(sizeof *s);
    if (!s) rb_raise(rb_eNoMemError, "Struct definition allocation failed");
    va_list ap; va_start(ap, name);
    for (s->members = 0; va_arg(ap, const char *); s->members++) {}
    va_end(ap);
    s->klass = rb_class_new(rb_cObject);
    s->next = struct_classes; struct_classes = s;
    return s->klass;
}
VALUE rb_struct_new(VALUE klass, ...) {
    for (StructClass *s = struct_classes; s; s = s->next) {
        if (s->klass != klass) continue;
        VALUE values[15];
        if (s->members > 15) break;
        va_list ap; va_start(ap, klass);
        for (int i = 0; i < s->members; i++) values[i] = va_arg(ap, VALUE);
        va_end(ap);
        return rb_funcallv(klass, rb_intern("new"), s->members, values);
    }
    rb_raise(rb_eNotImpError, "rb_struct_new of a class rb_struct_define did not make, or of over 15 members");
}
VALUE sp_cext_struct_get(VALUE value, int index) {
    VALUE field = sp_cext_range_field(sp_cext_rbval(value), index);
    if (field != Qundef) return field;
    VALUE at = INT2FIX(index);
    return rb_funcallv(value, rb_intern("[]"), 1, &at);
}
static void check_recorded(const char *kind, const char *name, const char *const *names, size_t index) {
    if (!names) return;
    const char *expected = names[index];
    if (name == expected || (name && expected && !strcmp(name, expected))) return;
    rb_raise(rb_eRuntimeError, "C extension Init defined the %s %s where the recorder saw %s",
             kind, name ? name : "allocator", expected ? expected : "allocator");
}
static void bind_function(const char *name, VALUE (*fn)(ANYARGS)) {
    if (!binding || next_function >= binding->count)
        sp_raise_cls("RuntimeError", "C extension definitions outside Init are unsupported");
    check_recorded("method", name, binding->function_names, next_function);
    if (!binding->method_ids) binding->method_ids = ruby_xcalloc(binding->count, sizeof(ID));
    binding->method_ids[next_function] = name ? rb_intern(name) : 0;
    binding->functions[next_function++] = fn;
}
void rb_define_method(VALUE owner,const char *name,VALUE (*fn)(ANYARGS),int arity) { (void)owner;(void)arity;bind_function(name,fn); }
void rb_define_protected_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { rb_define_method(o,n,f,a); }
void rb_define_private_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { rb_define_method(o,n,f,a); }
void rb_define_singleton_method(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { rb_define_method(o,n,f,a); }
void rb_define_module_function(VALUE o,const char *n,VALUE (*f)(ANYARGS),int a) { rb_define_method(o,n,f,a);rb_define_method(o,n,f,a); }
void rb_define_alloc_func(VALUE o,VALUE (*fn)(VALUE)) { (void)o;bind_function(NULL,(VALUE (*)(ANYARGS))fn); }
void rb_define_alias(VALUE o,const char *n,const char *old) { (void)o;(void)n;(void)old; }
void rb_define_attr(VALUE o,const char *n,int r,int w) { (void)o;(void)n;(void)r;(void)w; }
void rb_prepend_module(VALUE o,VALUE m) {
    (void)o;(void)m;
    if(!binding)sp_raise_cls("RuntimeError","C extension definitions outside Init are unsupported");
}
void rb_include_module(VALUE o,VALUE m) { (void)o;(void)m; }
void rb_extend_object(VALUE o,VALUE m) { (void)o;(void)m; }
void rb_undef_method(VALUE o,const char *n) { (void)o;(void)n; }
void rb_undef_alloc_func(VALUE o) { (void)o; }
#define SP_CEXT_NAME(var, name, module) &("\xff" name)[1],
static const char *const builtin_names[] = {SP_CEXT_BUILTINS(SP_CEXT_NAME) NULL};
#undef SP_CEXT_NAME
const char *sp_cext_builtin_name(const char *name) {
    for (int i = 0; builtin_names[i]; i++) if (!strcmp(name, builtin_names[i])) return builtin_names[i];
    return NULL;
}
static const char *const recorder_builtins[] = {"Exception","StandardError","RuntimeError","TypeError",
    "ArgumentError","RangeError","NoMemoryError","SystemCallError","NotImplementedError","LoadError","EOFError",
    "FrozenError",
#define SP_CEXT_ERROR_NAME(var, name) name,
    SP_CEXT_STANDARD_ERRORS(SP_CEXT_ERROR_NAME)
#undef SP_CEXT_ERROR_NAME
    NULL};
static int init_const_defined(VALUE outer,ID id,int inherit) {
    const char *name=rb_id2name(id);
    if(!name)rb_raise(rb_eArgError,"unknown constant ID");
    if(!binding)rb_raise(rb_eRuntimeError,"%s outside Init is unsupported",inherit?"rb_const_defined":"rb_const_defined_at");
    char *full=qualified(outer,name);int found=sp_cext_builtin_name(inherit?name:full)!=NULL;
    for(int i=0;recorder_builtins[i] && !found;i++)found=!strcmp(recorder_builtins[i],inherit?name:full);
    for(size_t i=0;i<init_path_count && !found;i++)found=!strcmp(init_paths[i].path,full);
    free(full);return found;
}
void rb_const_set(VALUE owner,ID id,VALUE value) {
    const char *name=rb_id2name(id);
    if(!name)rb_raise(rb_eArgError,"unknown constant ID");
    rb_define_const(owner,name,value);
}
int rb_const_defined(VALUE outer,ID id) { return init_const_defined(outer,id,1); }
int rb_const_defined_at(VALUE outer,ID id) { return init_const_defined(outer,id,0); }
void rb_define_const(VALUE o,const char *n,VALUE v) {
    if(!binding || next_constant>=binding->constant_count)sp_raise_cls("RuntimeError","C constant definitions outside Init are unsupported");
    check_recorded("constant", n, binding->constant_names, next_constant);
    char *full=qualified(o,n);init_path(full,(long)next_constant);free(full);
    binding->constants[next_constant]=v;
    VALUE *address=&binding->constants[next_constant++];
    if(sp_cext_register_address(address))init_roots->addresses[init_roots->count++]=address;
}
static void sp_cext_init_locked(sp_cext_extension *extension) {
    if (extension->initialized) return;
    sp_cext_builtin_id_fn = sp_builtin_id_of_name;
    sp_cext_exceptions_init();
#define BUILTIN(var,name) do { var=lookup(name);rb_gc_register_address(&var); } while(0)
#define SP_CEXT_INIT(var, name, module) BUILTIN(var,name);
    SP_CEXT_BUILTINS(SP_CEXT_INIT)
#undef SP_CEXT_INIT
#undef BUILTIN
    VALUE **addresses=extension->constant_count?malloc(extension->constant_count*sizeof(*addresses)):NULL;
    if(extension->constant_count && !addresses)rb_raise(rb_eNoMemError,"C extension Init root allocation failed");
    volatile InitRoots journal={addresses,0};
    volatile InitRoots *previous_roots=init_roots;
    sp_cext_arena_mark mark=sp_cext_arena_enter();
    const size_t call=sp_cext_call_enter();
    sp_cext_extension *previous=binding;
    size_t previous_function=next_function, previous_constant=next_constant, previous_anonymous=next_anonymous;
    int roots=sp_gc_nroots;
    volatile size_t previous_paths=init_path_count;
    jmp_buf frame;
    if(setjmp(frame)!=0) {
        CextExit left=cext_exit_take();
        sp_exc_disarm();
        for(size_t i=0;i<journal.count;i++) {
            rb_gc_unregister_address(addresses[i]);*addresses[i]=Qnil;
        }
        init_roots=previous_roots;free(addresses);binding=previous;
        free(extension->method_ids);extension->method_ids=NULL;
        next_function=previous_function;next_constant=previous_constant;next_anonymous=previous_anonymous;
        while(init_path_count>previous_paths)free(init_paths[--init_path_count].path);
        sp_cext_call_leave(call);sp_cext_arena_restore(mark);sp_gc_nroots=roots;
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    init_roots=&journal;binding=extension;next_function=0;next_constant=0;next_anonymous=0;extension->init();
    sp_exc_disarm();init_roots=previous_roots;free(addresses);binding=previous;
    while(init_path_count>previous_paths)free(init_paths[--init_path_count].path);
    next_function=previous_function;next_constant=previous_constant;next_anonymous=previous_anonymous;
    extension->initialized=1;
    sp_cext_call_leave(call);sp_cext_arena_restore(mark);
}
static sp_cext_data *data_if_typed(VALUE object) {
    sp_RbVal r=sp_cext_rbval(object);
    if(r.tag!=SP_TAG_OBJ || r.cls_id<0 || !r.v.p || !sp_cext_data_class_fn || !sp_cext_data_class_fn(r.cls_id))
        return NULL;
    return r.v.p;
}
int rb_typeddata_is_kind_of(VALUE value,const rb_data_type_t *type) {
    sp_cext_data *o=data_if_typed(value);
    return o && sp_cext_data_is_kind_of(o,type);
}
static sp_cext_data *data_object(VALUE object) {
    sp_cext_data *o=data_if_typed(object);
    if(!o)rb_raise(rb_eTypeError,"expected TypedData object");
    return o;
}
static VALUE dispatch(int, const char *, VALUE, int, const VALUE *, sp_Proc *);
VALUE rb_obj_alloc(VALUE klass) {
    rb_check_type(klass,T_CLASS);
    if(!strcmp(class_name(klass),"Object"))return sp_cext_value(sp_cext_plain_object_new());
    sp_RbVal value=sp_cext_rbval(klass);
    if(value.tag==SP_TAG_CLASS && (sp_class_is_module_fn ? sp_class_is_module_fn : sp_builtin_class_is_module)(sp_unbox_class(value)))
        rb_raise(rb_eTypeError,"wrong argument type Module (expected Class)");
    if(value.tag==SP_TAG_CLASS && value.cls_id>=0 && sp_cext_data_class_fn && sp_cext_data_class_fn(value.cls_id))
        return sp_cext_value(sp_box_obj(sp_cext_class_alloc_fn(value.cls_id),value.cls_id));
    if(value.tag==SP_TAG_CLASS)
        return dispatch(9,"allocate",klass,0,NULL,NULL);
    rb_raise(rb_eTypeError,"class has no C extension allocation hook");
}
VALUE rb_data_typed_object_wrap(VALUE klass,void *data,const rb_data_type_t *type) {
    sp_RbVal k=sp_cext_rbval(klass);
    if(k.tag!=SP_TAG_CLASS || k.cls_id==SP_CLASS_BY_NAME || k.cls_id<0 || !sp_cext_object_alloc_fn ||
       !sp_cext_data_class_fn || !sp_cext_data_class_fn((int)k.v.i)) rb_raise(rb_eTypeError,"class has no TypedData layout");
    void *ptr=sp_cext_object_alloc_fn((int)k.v.i);
    sp_cext_data *o=ptr; o->cext_data=data; o->cext_type=type;
    if(!(type->flags&RUBY_TYPED_WB_PROTECTED))sp_gc_pin_remembered(ptr);
    return sp_cext_value(sp_box_obj(ptr,(int)k.v.i));
}
void *rb_data_typed_object_zalloc(VALUE klass,size_t size,const rb_data_type_t *type,VALUE *value) {
    VALUE object=rb_data_typed_object_wrap(klass,NULL,type);
    void *data=calloc(1,size); if(!data)rb_raise(rb_eNoMemError,"TypedData allocation failed");
    data_object(object)->cext_data=data;
    *value=object;return data;
}
static const char *type_word(VALUE value) {
    return value==Qnil ? "nil" : value==Qtrue ? "true" : value==Qfalse ? "false" : rb_obj_classname(value);
}
/* Extension entry holds the extension lock. Share one descriptor per callback pair. */
static const rb_data_type_t *untyped_data_type(RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
    struct descriptor { rb_data_type_t type; struct descriptor *next; };
    static struct descriptor *types;
    for (struct descriptor *d = types; d; d = d->next)
        if (d->type.function.dmark == mark && d->type.function.dfree == dfree) return &d->type;
    struct descriptor *d = ZALLOC(struct descriptor);
    d->type.function.dmark = mark;
    d->type.function.dfree = dfree;
    d->next = types;
    types = d;
    return &d->type;
}
VALUE rb_data_object_wrap(VALUE klass, void *data, RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
    return rb_data_typed_object_wrap(klass, data, untyped_data_type(mark, dfree));
}
VALUE rb_data_object_zalloc(VALUE klass, size_t size, RUBY_DATA_FUNC mark, RUBY_DATA_FUNC dfree) {
    VALUE obj;
    rb_data_typed_object_zalloc(klass, size, untyped_data_type(mark, dfree), &obj);
    return obj;
}
void *rb_check_typeddata(VALUE value,const rb_data_type_t *type) {
    sp_cext_data *o=data_if_typed(value);
    if(o && sp_cext_data_is_kind_of(o,type))return o->cext_data;
    const char *actual=o && o->cext_type ? o->cext_type->wrap_struct_name : NULL;
    if(!actual)actual=type_word(value);   /* (an untyped wrapper's type has no name) */
    rb_raise(rb_eTypeError,"wrong argument type %s (expected %s)",actual,type->wrap_struct_name);
}
void **sp_cext_data_slot(VALUE value) { return &data_object(value)->cext_data; }
void *sp_cext_data_ptr(VALUE value) { return *sp_cext_data_slot(value); }
const rb_data_type_t *sp_cext_data_type(VALUE value) { return data_object(value)->cext_type; }
/* Does v have the conversion method, a private one too? The stub answers as
 * CRuby's rb_check_funcall looks (analyze_cext.c). */
static int has_conversion(VALUE v,ID id) {
    return RTEST(rb_funcall(v,rb_intern("__cext_respond_to?"),1,ID2SYM(id)));
}
/* CRuby's float_out_of_range */
static void float_out_of_range(double d,const char *type) {
    char text[32];
    if(isnan(d))snprintf(text,sizeof text,"NaN");
    else if(isinf(d))snprintf(text,sizeof text,d<0?"-Inf":"Inf");
    else snprintf(text,sizeof text,"%-.10g",d);
    rb_raise(rb_eRangeError,"float %s out of range of %s",text,type);
}
int sp_cext_rational_to_int, sp_cext_complex_to_int;
static VALUE dispatch(int, const char *, VALUE, int, const VALUE *, sp_Proc *);
/* the class of a Rational or a Complex, NULL for any other value */
static const char *numeric_name(sp_RbVal number) {
    if(number.tag!=SP_TAG_OBJ)return NULL;
    if(number.cls_id==SP_BUILTIN_COMPLEX)return "Complex";
    return number.cls_id==SP_BUILTIN_RATIONAL || number.cls_id==SP_BUILTIN_BIG_RATIONAL ? "Rational" : NULL;
}
static int numeric_to_int_route(sp_RbVal number) {
    if(!numeric_name(number))return SP_CEXT_TO_INT_NONE;
    return number.cls_id==SP_BUILTIN_COMPLEX ? sp_cext_complex_to_int : sp_cext_rational_to_int;
}
static void refuse_to_int(sp_RbVal number) {
    if(numeric_to_int_route(number)==SP_CEXT_TO_INT_REFUSED)
        rb_raise(rb_eNotImpError,"converting a %s is supported only where the program's to_int is a def in the class's body",numeric_name(number));
}
/* a Rational or a Complex as its to_int answers, the program's own where it defines one; any other value as it is */
static sp_RbVal integer_part(VALUE value) {
    sp_RbVal number=sp_cext_rbval(value);
    int route=numeric_to_int_route(number);
    if(route==SP_CEXT_TO_INT_BUILTIN)return sp_cext_integer_part(number);
    if(route==SP_CEXT_TO_INT_NONE)return number;
    const char *name=numeric_name(number);
    refuse_to_int(number);
    VALUE converted=dispatch(0,"to_int",value,0,NULL,NULL);
    number=sp_cext_rbval(converted);
    if(number.tag!=SP_TAG_INT && number.tag!=SP_TAG_BIGINT)
        rb_raise(rb_eTypeError,"can't convert %s to Integer (%s#to_int gives %s)",name,name,rb_class2name(rb_obj_class(converted)));
    return number;
}
/* sp_cext_allocate is defined below with sp_cext_init and sp_cext_invoke. */
sp_RbVal sp_cext_duplicate(sp_RbVal value,int keep_frozen) {
    if(value.tag!=SP_TAG_OBJ || !value.v.p || value.cls_id<0 || !sp_cext_data_class_fn || !sp_cext_data_class_fn(value.cls_id))return value;
    value.cls_id=(int)((sp_cext_data *)value.v.p)->cls_id;
    SP_GC_ROOT_RBVAL(value);
    void *src=value.v.p;
    sp_gc_hdr *hdr=(sp_gc_hdr *)src-1;
    size_t size=hdr->size-sizeof(*hdr);
    void *ptr=sp_cext_class_alloc_fn(value.cls_id);SP_GC_ROOT(ptr);
    sp_cext_data *fresh=ptr;
    void *data=fresh->cext_data;const rb_data_type_t *type=fresh->cext_type;
    memcpy(ptr,src,size);fresh->cext_data=data;fresh->cext_type=type;
    sp_RbVal copy=value;copy.v.p=ptr;
    if(sp_user_init_copy_hook_lib)sp_user_init_copy_hook_lib(copy,value,keep_frozen);
    if(keep_frozen && hdr->frozen)((sp_gc_hdr *)ptr-1)->frozen=1;
    return copy;
}
size_t sp_bigint_to_le_bytes(sp_Bigint *, unsigned char *, size_t);
static VALUE implicit_integer(VALUE v,int strict) {
    if(FIXNUM_P(v) || RB_TYPE_P(v,T_BIGNUM))return v;
    sp_RbVal value=sp_cext_rbval(v);
    if(value.tag==SP_TAG_FLT || numeric_to_int_route(value)==SP_CEXT_TO_INT_BUILTIN)
        return sp_cext_value(sp_cext_integer_part(value));
    refuse_to_int(value);
    /* (a Rational or a Complex whose to_int the program undefines has none) */
    int undefined=numeric_name(value) && numeric_to_int_route(value)==SP_CEXT_TO_INT_NONE;
    if(!undefined && has_conversion(v,rb_intern("to_int"))) {
        VALUE n=rb_funcall(v,rb_intern("to_int"),0);
        if(FIXNUM_P(n) || RB_TYPE_P(n,T_BIGNUM))return n;
        if(!strict)return Qnil;
        const char *name=rb_obj_classname(v);
        rb_raise(rb_eTypeError,"can't convert %s to Integer (%s#to_int gives %s)",name,name,rb_obj_classname(n));
    }
    if(!strict)return Qnil;
    const char *name=v==Qnil ? "nil" : v==Qtrue ? "true" : v==Qfalse ? "false" : rb_obj_classname(v);
    rb_raise(rb_eTypeError,"no implicit conversion of %s into Integer",name);
}
VALUE rb_to_int(VALUE v) { return implicit_integer(v,1); }
VALUE rb_check_to_int(VALUE v) { return implicit_integer(v,0); }
/* NUM2LONG and NUM2INT answer as CRuby's rb_num2long / rb_num2int, with the
 * same messages; an object of the program converts through its to_int. */
long rb_num2long(VALUE value) {
    sp_RbVal number=integer_part(value);
    if(number.tag==SP_TAG_INT)return (long)number.v.i;
    if(number.tag==SP_TAG_FLT) {
        double d=number.v.f;
        if(d<-(double)LONG_MIN && d>=(double)LONG_MIN)return (long)d;
        float_out_of_range(d,"integer");
    }
    if(number.tag==SP_TAG_BIGINT) {
        /* (-(2**63) fits and is held as a Bignum, its bit length one short of a long's) */
        sp_Bigint *b=(sp_Bigint *)number.v.p;
        if(sp_bigint_bit_length(b)<(intptr_t)(sizeof(long)*8)) {
            unsigned char bytes[8]={0};
            sp_bigint_to_le_bytes(b,bytes,sizeof bytes);
            unsigned long n=0;
            for(int i=(int)sizeof n-1;i>=0;i--)n=(n<<8)|bytes[i];
            return (long)(sp_bigint_sign(b)<0 ? 0UL-n : n);
        }
        rb_raise(rb_eRangeError,"bignum too big to convert into 'long'");
    }
    if(number.tag==SP_TAG_OBJ && number.cls_id>=0)
        return (long)call_ruby_unlocked(CEXT_OBJECT_TO_INT, NULL, number, 0, NULL, NULL, NULL).v.i;
    if(number.tag==SP_TAG_NIL)rb_raise(rb_eTypeError,"no implicit conversion from nil to integer");
    if(number.tag==SP_TAG_BOOL)rb_raise(rb_eTypeError,"no implicit conversion of %s into Integer",number.v.b?"true":"false");
    rb_raise(rb_eTypeError,"no implicit conversion of %s into Integer",rb_class2name(rb_obj_class(value)));
}
int rb_num2int(VALUE value) {
    return rb_long2int(rb_num2long(value));
}
/* NUM2LL: CRuby's rb_num2ll names the kind it cannot convert */
long long rb_num2ll(VALUE value) {
    sp_RbVal number=integer_part(value);
    value=sp_cext_value(number);
    if(number.tag==SP_TAG_FLT && !(number.v.f<9223372036854775808.0 && number.v.f>=-9223372036854775808.0))
        float_out_of_range(number.v.f,"long long");
    if(number.tag==SP_TAG_NIL)rb_raise(rb_eTypeError,"no implicit conversion from nil");
    if(number.tag==SP_TAG_BOOL)rb_raise(rb_eTypeError,"no implicit conversion from boolean");
    if(sp_rbval_is_string(number))
        rb_raise(rb_eTypeError,"no implicit conversion from string");
    if(number.tag==SP_TAG_BIGINT && sp_bigint_bit_length((sp_Bigint *)number.v.p)>=64)
        rb_raise(rb_eRangeError,"bignum too big to convert into 'long long'");
    return (long long)rb_num2long(value);
}
short rb_num2short(VALUE value) {
    long number=rb_num2long(value);
    if(number>SHRT_MAX)rb_raise(rb_eRangeError,"integer %ld too big to convert to 'short'",number);
    if(number<SHRT_MIN)rb_raise(rb_eRangeError,"integer %ld too small to convert to 'short'",number);
    return (short)number;
}
unsigned short rb_num2ushort(VALUE value) {
    long number=rb_num2long(value);
    if(number>USHRT_MAX)rb_raise(rb_eRangeError,"integer %ld too big to convert to 'unsigned short'",number);
    if(number<SHRT_MIN)rb_raise(rb_eRangeError,"integer %ld too small to convert to 'unsigned short'",number);
    return (unsigned short)number;
}
/* NUM2CHR: a String's first byte, else the number's low byte, as CRuby's rb_num2char_inline */
char rb_num2chr(VALUE value) {
    if(RB_TYPE_P(value,T_STRING) && RSTRING_LEN(value)>=1)return RSTRING_PTR(value)[0];
    return (char)(rb_num2int(value)&0xff);
}
/* NUM2ULONG / NUM2ULL as CRuby's rb_num2ulong / rb_num2ull: a negative number
 * down to the signed minimum wraps, a Bignum or a Float up to the unsigned
 * maximum converts, past either end raises CRuby's RangeError */
static unsigned long long num2unsigned(sp_RbVal number,const char *type) {
    VALUE value=sp_cext_value(number);
    if(number.tag==SP_TAG_NIL)rb_raise(rb_eTypeError,"no implicit conversion of nil into Integer");
    if(number.tag==SP_TAG_BIGINT) {
        sp_Bigint *b=(sp_Bigint *)number.v.p;
        int negative=sp_bigint_sign(b)<0;
        /* (a negative Bignum is a magnitude here: -(2**63), which a Bignum may hold, still wraps) */
        /* (the magnitude's size: -(2**64) has a bit length of 64) */
        if(rb_absint_size(value,NULL)>8)rb_raise(rb_eRangeError,"bignum too big to convert into '%s'",type);
        unsigned char bytes[8]={0};
        sp_bigint_to_le_bytes(b,bytes,sizeof bytes);
        unsigned long long n=0;
        for(int i=7;i>=0;i--)n=(n<<8)|bytes[i];
        if(!negative)return n;
        if(n>9223372036854775808ULL)rb_raise(rb_eRangeError,"bignum out of range of %s",type);
        return 0ULL-n;
    }
    if(number.tag==SP_TAG_FLT) {
        double d=number.v.f;
        if(d<9223372036854775808.0 && d>=-9223372036854775808.0)return (unsigned long long)(long long)d;
        if(d>=0 && d<18446744073709551616.0)return (unsigned long long)d;
        /* (CRuby names Integer for unsigned long here, the type for unsigned long long) */
        float_out_of_range(d,strcmp(type,"unsigned long") ? type : "integer");
    }
    return (unsigned long long)rb_num2long(value);
}
unsigned int rb_num2uint(VALUE value) {
    sp_RbVal number=integer_part(value);
    unsigned long long n=num2unsigned(number,"unsigned long");
    int negative=number.tag==SP_TAG_BIGINT ? sp_bigint_sign((sp_Bigint *)number.v.p)<0 :
                 number.tag==SP_TAG_FLT ? number.v.f<=-1.0 : (long long)n<0;
    if(negative && (long long)n<INT_MIN)rb_raise(rb_eRangeError,"integer %lld too small to convert to 'unsigned int'",(long long)n);
    if(!negative && n>UINT_MAX)rb_raise(rb_eRangeError,"integer %llu too big to convert to 'unsigned int'",n);
    return (unsigned int)n;
}
static sp_RbVal integer(VALUE value) {
    sp_RbVal number=sp_cext_rbval(value);
    if(number.tag!=SP_TAG_INT && number.tag!=SP_TAG_BIGINT)rb_raise(rb_eTypeError,"expected an Integer");
    return number;
}
int sp_cext_integer_sign(VALUE value) {
    sp_RbVal number=integer(value);
    if(number.tag==SP_TAG_BIGINT)return sp_bigint_sign((sp_Bigint *)number.v.p);
    return number.v.i<0 ? -1 : number.v.i>0;
}
size_t rb_absint_size(VALUE value,int *leading_zero_bits) {
    sp_RbVal number=integer(value);
    size_t size;
    unsigned char top=0;
    if(number.tag==SP_TAG_BIGINT) {
        sp_Bigint *b=(sp_Bigint *)number.v.p;
        /* (the bit length of a negative one is that of its magnitude less one) */
        size_t room=(size_t)sp_bigint_bit_length(b)/8+2;
        unsigned char *bytes=calloc(room,1);
        if(!bytes)rb_raise(rb_eNoMemError,"Integer size allocation failed");
        sp_bigint_to_le_bytes(b,bytes,room);
        for(size=room;size && !bytes[size-1];size--);
        if(size)top=bytes[size-1];
        free(bytes);
    }
    else {
        uint64_t magnitude=number.v.i<0 ? 0-(uint64_t)number.v.i : (uint64_t)number.v.i;
        for(size=0;magnitude;size++,magnitude>>=8)top=(unsigned char)magnitude;
    }
    if(leading_zero_bits) {
        int zeros=0;
        if(size)while(!(top & (0x80>>zeros)))zeros++;
        *leading_zero_bits=zeros;
    }
    return size;
}
size_t rb_absint_numwords(VALUE value,size_t width,size_t *unused) {
    int leading;
    size_t bytes=rb_absint_size(value,&leading);
    if(!width || bytes>SIZE_MAX/CHAR_BIT)return SIZE_MAX;
    size_t bits=bytes*CHAR_BIT-(size_t)leading;
    size_t remainder=bits%width;
    if(unused)*unused=remainder ? width-remainder : 0;
    return bits/width+(remainder!=0);
}
long long rb_big2ll(VALUE value) {
    sp_RbVal number=integer(value);
    if(number.tag==SP_TAG_INT)return (long long)number.v.i;
    int leading,negative=sp_cext_integer_sign(value)<0;
    size_t size=rb_absint_size(value,&leading);
    unsigned long long low=0;
    if(size<=8) {
        unsigned char bytes[8]={0};
        sp_bigint_to_le_bytes((sp_Bigint *)number.v.p,bytes,sizeof bytes);
        for(int i=7;i>=0;i--)low=(low<<8)|bytes[i];
    }
    if(size>8 || low>(unsigned long long)INT64_MAX+(negative ? 1 : 0))
        rb_raise(rb_eRangeError,"bignum too big to convert into 'long long'");
    return negative ? (long long)(0ULL-low) : (long long)low;
}
unsigned long long rb_big2ull(VALUE value) { return num2unsigned(integer(value),"unsigned long long"); }
/* Keep the Bignum tag until rb_big_norm, including for a small integer. */
VALUE rb_int2big(intptr_t n) {
    return sp_cext_value((sp_RbVal){SP_TAG_BIGINT,0,{.p=sp_bigint_new_int(n)}});
}
VALUE rb_uint2big(uintptr_t n) {
    return n<=INTPTR_MAX ? rb_int2big((intptr_t)n) : ULL2NUM(n);
}
VALUE rb_big_norm(VALUE v) {
    sp_RbVal number=integer(v);
    return sp_cext_value(number.tag==SP_TAG_BIGINT ? sp_box_bigint(number.v.p) : number);
}
VALUE rb_dbl2big(double d) { return sp_cext_value(sp_cext_double_to_integer(d)); }
unsigned long rb_num2ulong(VALUE value) { return (unsigned long)num2unsigned(integer_part(value),"unsigned long"); }
unsigned long long rb_num2ull(VALUE value) { return num2unsigned(integer_part(value),"unsigned long long"); }
VALUE rb_ull2inum(unsigned long long number) {
    if(number<=(unsigned long long)INT64_MAX)return sp_cext_value(sp_box_int((int64_t)number));
    /* past the word: twice its upper 63 bits, plus its low bit */
    sp_Bigint *half=sp_bigint_new_int((int64_t)(number>>1));SP_GC_ROOT(half);
    sp_Bigint *two=sp_bigint_new_int(2);SP_GC_ROOT(two);
    sp_Bigint *twice=sp_bigint_mul(half,two);SP_GC_ROOT(twice);
    sp_Bigint *bit=sp_bigint_new_int((int64_t)(number&1));SP_GC_ROOT(bit);
    return sp_cext_value(sp_box_bigint(sp_bigint_add(twice,bit)));
}
VALUE rb_int2inum(intptr_t n) { return LL2NUM(n); }
VALUE rb_uint2inum(uintptr_t n) { return ULL2NUM(n); }
VALUE rb_Rational(VALUE a,VALUE b) {
    return sp_cext_value(sp_cext_rational(sp_cext_rbval(a),sp_cext_rbval(b)));
}
VALUE rb_complex_new(VALUE a,VALUE b) {
    return sp_cext_value(sp_marv_box_complex(sp_cext_rbval(a),sp_cext_rbval(b)));
}
static struct timespec time_parts(VALUE value, int interval) {
    sp_RbVal v = sp_cext_rbval(value);
    int64_t sec;
    long ns = 0;
    if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) {
        sec = NUM2LL(value);
    } else if (v.tag == SP_TAG_FLT) {
        double whole, frac = modf(v.v.f, &whole);
        if (interval && v.v.f < 0) rb_raise(rb_eArgError, "time interval must not be negative");
        if (!(whole >= -0x1p63 && whole < 0x1p63)) rb_raise(rb_eRangeError, "%f out of Time range", v.v.f);
        sec = (int64_t)whole;
        ns = (long)round(frac * 1e9);
        if (ns < 0) { ns += 1000000000; sec--; }
        if (ns == 1000000000) { ns = 0; sec++; }
    } else if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RATIONAL) {
        sp_Rational *r = v.v.p;
        sp_Time t = sp_timev_at_div(r->num, r->den);
        sec = t.tv_sec;
        ns = t.tv_nsec;
    } else if (!interval && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME) {
        sp_Time *t = v.v.p;
        sec = t->tv_sec;
        ns = t->tv_nsec;
    } else {
        rb_raise(rb_eTypeError, "can't convert %s into %s", rb_obj_classname(value), interval ? "time interval" : "time");
    }
    if (interval && sec < 0) rb_raise(rb_eArgError, "time interval must not be negative");
    if ((int64_t)(time_t)sec != sec) rb_raise(rb_eRangeError, "time out of range");
    return (struct timespec){.tv_sec = (time_t)sec, .tv_nsec = ns};
}
static struct timeval as_timeval(struct timespec t) {
    return (struct timeval){.tv_sec = t.tv_sec, .tv_usec = t.tv_nsec / 1000};
}
struct timespec rb_time_timespec(VALUE v) { return time_parts(v, 0); }
struct timespec rb_time_timespec_interval(VALUE v) { return time_parts(v, 1); }
struct timeval rb_time_timeval(VALUE v) { return as_timeval(time_parts(v, 0)); }
struct timeval rb_time_interval(VALUE v) { return as_timeval(time_parts(v, 1)); }

extern double sp_poly_Float(sp_RbVal);
VALUE rb_Float(VALUE v) {
    if(RB_TYPE_P(v,T_OBJECT) && rb_obj_respond_to(v,rb_intern("to_f"),1)) {
        VALUE result=rb_funcall(v,rb_intern("to_f"),0);
        if(RB_TYPE_P(result,T_FLOAT))return result;
        const char *name=rb_obj_classname(v);
        rb_raise(rb_eTypeError,"can't convert %s to Float (%s#to_f gives %s)",name,name,rb_obj_classname(result));
    }
    return DBL2NUM(sp_poly_Float(sp_cext_rbval(v)));
}
double rb_big2dbl(VALUE v) { return rb_num2dbl(v); }
double rb_float_value(VALUE v) { return rb_num2dbl(v); }
extern sp_float sp_str_to_f_cruby(const char *);
extern sp_float sp_str_to_f_strict(const char *);
double rb_str_to_dbl(VALUE value,int strict) {
    const char *bytes=RSTRING_PTR(value);
    return strict ? sp_str_to_f_strict(bytes) : sp_str_to_f_cruby(bytes);
}
double rb_cstr_to_dbl(const char *text,int strict) {
    if(!strict)return sp_str_to_f_cruby(text);
    return rb_str_to_dbl(rb_utf8_str_new_cstr(text),strict);
}
double rb_num2dbl(VALUE value) { return sp_cext_num2dbl(sp_cext_rbval(value)); }
VALUE rb_rational_num(VALUE v) { return sp_cext_value(sp_cext_rational_num(sp_cext_rbval(v))); }
VALUE rb_rational_den(VALUE v) { return sp_cext_value(sp_cext_rational_den(sp_cext_rbval(v))); }
VALUE rb_complex_real(VALUE v) { return sp_cext_value(sp_cext_complex_real(sp_cext_rbval(v))); }
VALUE rb_complex_imag(VALUE v) { return sp_cext_value(sp_cext_complex_imag(sp_cext_rbval(v))); }
static void pack_check(size_t numwords,size_t wordsize,size_t nails,int flags,int taken) {
    int word_order=flags & (INTEGER_PACK_MSWORD_FIRST|INTEGER_PACK_LSWORD_FIRST);
    int byte_order=flags & (INTEGER_PACK_MSBYTE_FIRST|INTEGER_PACK_LSBYTE_FIRST|INTEGER_PACK_NATIVE_BYTE_ORDER);
    if(flags & ~taken)rb_raise(rb_eArgError,"unsupported flags specified");
    if(!word_order){ if(numwords>1)rb_raise(rb_eArgError,"word order not specified"); }
    else if(word_order & (word_order-1))rb_raise(rb_eArgError,"unexpected word order");
    if(!byte_order)rb_raise(rb_eArgError,"byte order not specified");
    if(byte_order & (byte_order-1))rb_raise(rb_eArgError,"unexpected byte order");
    if(!wordsize)rb_raise(rb_eArgError,"invalid wordsize: %zu",wordsize);
    if(wordsize>SIZE_MAX/2)rb_raise(rb_eArgError,"too big wordsize: %zu",wordsize);
    if(wordsize<=nails/8)rb_raise(rb_eArgError,"too big nails: %zu",nails);
    if(SIZE_MAX/wordsize<numwords)rb_raise(rb_eArgError,"too big numwords * wordsize: %zu * %zu",numwords,wordsize);
}
/* n units of size bytes, the last one first */
static void bytes_reverse(unsigned char *p,size_t n,size_t size) {
    for(size_t i=0;i<n/2;i++)
        for(size_t j=0;j<size;j++) {
            unsigned char b=p[i*size+j];
            p[i*size+j]=p[(n-1-i)*size+j];
            p[(n-1-i)*size+j]=b;
        }
}
sp_Bigint *sp_bigint_from_le_bytes(int, const unsigned char *, size_t);
VALUE rb_integer_unpack(const void *words,size_t numwords,size_t wordsize,size_t nails,int flags) {
    pack_check(numwords,wordsize,nails,flags,INTEGER_PACK_MSWORD_FIRST|INTEGER_PACK_LSWORD_FIRST|
        INTEGER_PACK_MSBYTE_FIRST|INTEGER_PACK_LSBYTE_FIRST|INTEGER_PACK_NATIVE_BYTE_ORDER|
        INTEGER_PACK_2COMP|INTEGER_PACK_NEGATIVE|INTEGER_PACK_FORCE_BIGNUM|INTEGER_PACK_FORCE_GENERIC_IMPLEMENTATION);
    const unsigned char *in=words;
    const int native=1;
    int little=flags&INTEGER_PACK_NATIVE_BYTE_ORDER ? *(const unsigned char *)&native : !!(flags&INTEGER_PACK_LSBYTE_FIRST);
    size_t width=wordsize-nails/8;
    if(numwords*width>=SIZE_MAX/2)rb_raise(rb_eArgError,"integer too large");
    unsigned char local[32], *bytes=local;
    VALUE storage;
    if(numwords*width>=sizeof local)bytes=sp_cext_allocv(&storage,1,numwords*width+1);

    /* Gather the payload bits from least significant to most significant.
     * The high nails of each word do not contribute to the sign. */
    size_t n=0;
    unsigned bits=0, pending=0;
    for(size_t i=0;i<numwords;i++) {
        size_t word=flags&INTEGER_PACK_MSWORD_FIRST ? numwords-1-i : i;
        for(size_t j=0;j<width;j++) {
            unsigned b=in[word*wordsize+(little ? j : wordsize-1-j)];
            unsigned take=j+1==width ? 8-nails%8 : 8;
            pending|=(b&((1u<<take)-1))<<bits;
            bits+=take;
            if(bits>=8) { bytes[n++]=(unsigned char)pending;pending>>=8;bits-=8; }
        }
    }
    int two=flags&INTEGER_PACK_2COMP;
    int negative=flags&INTEGER_PACK_NEGATIVE;
    if(bits) {
        if(two && (negative || (pending&(1u<<(bits-1)))))pending|=0xffu<<bits;
        bytes[n++]=(unsigned char)pending;
    }
    if(two && n && (bytes[n-1]&0x80))negative=1;
    if(two && negative) {
        unsigned carry=1;
        for(size_t i=0;i<n;i++) {
            unsigned b=(bytes[i]^0xff)+carry;
            bytes[i]=(unsigned char)b;
            carry=b>>8;
        }
        if(carry)bytes[n++]=1;
    }
    while(n && !bytes[n-1])n--;
    if(n<=8 && !(flags&INTEGER_PACK_FORCE_BIGNUM)) {
        uint64_t low=0;
        for(size_t i=n;i>0;i--)low=(low<<8)|bytes[i-1];
        if(!negative)return ULL2NUM(low);
        if(low<=((uint64_t)1<<63))return LL2NUM((int64_t)(0-low));
    }
    sp_RbVal number=sp_box_bigint(sp_bigint_from_le_bytes(negative!=0,bytes,n));
    return number.tag==SP_TAG_INT && flags&INTEGER_PACK_FORCE_BIGNUM ? sp_cext_small_bignum(number.v.i) : sp_cext_value(number);
}
int rb_integer_pack(VALUE value,void *words,size_t numwords,size_t wordsize,size_t nails,int flags) {
    sp_RbVal number=sp_cext_rbval(value);
    if(number.tag!=SP_TAG_INT && number.tag!=SP_TAG_BIGINT)number=sp_box_int(rb_num2long(value));
    pack_check(numwords,wordsize,nails,flags,INTEGER_PACK_MSWORD_FIRST|INTEGER_PACK_LSWORD_FIRST|INTEGER_PACK_MSBYTE_FIRST|
                       INTEGER_PACK_LSBYTE_FIRST|INTEGER_PACK_NATIVE_BYTE_ORDER|INTEGER_PACK_2COMP|INTEGER_PACK_FORCE_GENERIC_IMPLEMENTATION);
    if(nails)rb_raise(rb_eNotImpError,"rb_integer_pack does not support nail bits");
    int sign=sp_cext_integer_pack(number,words,numwords*wordsize,(flags & INTEGER_PACK_2COMP)!=0);
    int low_first=1;
    low_first=flags & INTEGER_PACK_NATIVE_BYTE_ORDER ? *(char *)&low_first : (flags & INTEGER_PACK_LSBYTE_FIRST)!=0;
    if(!low_first)for(size_t i=0;i<numwords;i++)bytes_reverse((unsigned char *)words+i*wordsize,wordsize,1);
    if(flags & INTEGER_PACK_MSWORD_FIRST)bytes_reverse(words,numwords,wordsize);
    return sign;
}
extern sp_RbVal sp_str_to_i_promote(const char *,sp_int,int);
extern sp_int sp_int_negative_base(const char *,sp_int);
VALUE rb_str_to_inum(VALUE str,int base,int strict) {
    const char *s=RSTRING_PTR(str);
    if(strict && memchr(s,0,(size_t)RSTRING_LEN(str)))
        rb_raise(rb_eArgError,"invalid value for Integer(): %+"PRIsVALUE,str);
    return sp_cext_value(sp_str_to_i_promote(s,sp_int_negative_base(s,base),strict ? 1 : 0));
}
VALUE rb_cstr_to_inum(const char *s,int base,int strict) {
    VALUE text=rb_utf8_str_new_cstr(s);
    /* CRuby's C string parser skips prefix detection for a nonpositive radix. */
    if(base<=0) {
        if(base==INT_MIN)rb_raise(rb_eArgError,"invalid radix %d",base);
        base=base < -1 ? -base : 10;
        const char *p=RSTRING_PTR(text);
        p+=strspn(p," \t\n\r\v\f");
        if(*p=='+' || *p=='-')p++;
        char mark=base==16 ? 'x' : base==10 ? 'd' : base==8 ? 'o' : base==2 ? 'b' : 0;
        if(mark && *p=='0' && (p[1]|0x20)==mark) {
            if(strict)rb_raise(rb_eArgError,"invalid value for Integer(): %+"PRIsVALUE,text);
            return INT2FIX(0);
        }
    }
    return rb_str_to_inum(text,base,strict);
}
VALUE rb_cstr2inum(const char *s,int base) { return rb_cstr_to_inum(s,base,base==0); }
extern void sp_raise_frozen_obj(sp_RbVal,const char *) SP_CEXT_NORETURN;
void rb_error_frozen_object(VALUE v) {
    sp_raise_frozen_obj(sp_cext_rbval(v),sp_sprintf("can't modify frozen %s",rb_obj_classname(v)));
}
void rb_error_frozen(const char *what) { rb_raise(rb_eFrozenError,"can't modify frozen %s",what); }
void rb_check_frozen(VALUE v) { if(OBJ_FROZEN(v))rb_error_frozen_object(v); }
sp_int sp_poly_object_id(sp_RbVal);
VALUE rb_obj_id(VALUE value) { return LL2NUM(sp_poly_object_id(sp_cext_rbval(value))); }
extern void sp_raise_frozen_obj(sp_RbVal, const char *) SP_CEXT_NORETURN;
VALUE rb_obj_init_copy(VALUE obj, VALUE orig) {
    if (obj == orig) return obj;
    if (OBJ_FROZEN(obj))
        sp_raise_frozen_obj(sp_cext_rbval(obj), sp_sprintf("can't modify frozen %s", rb_obj_classname(obj)));
    if (rb_obj_class(obj) != rb_obj_class(orig))
        rb_raise(rb_eTypeError, "initialize_copy should take same class object");
    return obj;
}
void rb_io_check_initialized(rb_io_t *io) {
    if(!io)sp_raise_cls("IOError","uninitialized stream");
}
void rb_io_check_closed(rb_io_t *io) {
    rb_io_check_initialized(io);
    if(io->fd<0)sp_raise_cls("IOError","closed stream");
}
VALUE rb_io_taint_check(VALUE v) { rb_check_frozen(v);return v; }
VALUE rb_obj_frozen_p(VALUE value) { return sp_cext_frozen(sp_cext_rbval(value)) ? Qtrue : Qfalse; }
VALUE rb_io_path(VALUE io) {
    sp_RbVal value = sp_cext_rbval(io);
    if (value.tag != SP_TAG_OBJ || value.cls_id != SP_BUILTIN_IO ||
        !value.v.p || ((sp_File *)value.v.p)->stat_snap)
        rb_raise(rb_eTypeError, "wrong argument type %s (expected File)", rb_obj_classname(io));
    const char *path = ((sp_File *)value.v.p)->path;
    return path && *path ? rb_utf8_str_new_cstr(path) : Qnil;
}
const char *rb_obj_classname(VALUE value) { return rb_class2name(rb_obj_class(value)); }
VALUE rb_obj_is_instance_of(VALUE value,VALUE klass) {
    sp_RbVal k=sp_cext_rbval(klass);
    if(k.tag!=SP_TAG_CLASS)rb_raise(rb_eTypeError,"class or module required");
    sp_RbVal c=sp_cext_object_class(sp_cext_rbval(value));
    if(c.tag!=SP_TAG_CLASS)return Qfalse;
    if(c.cls_id!=SP_CLASS_BY_NAME && k.cls_id!=SP_CLASS_BY_NAME)
        return c.cls_id==k.cls_id ? Qtrue : Qfalse;
    if(sp_sclass_id_p(c.cls_id) || sp_sclass_id_p(k.cls_id))return Qfalse;
    const char *cn=c.cls_id==SP_CLASS_BY_NAME ? c.v.s : sp_obj_cls_name_fn ? sp_obj_cls_name_fn((int)c.v.i) : NULL;
    const char *kn=k.cls_id==SP_CLASS_BY_NAME ? k.v.s : sp_obj_cls_name_fn ? sp_obj_cls_name_fn((int)k.v.i) : NULL;
    return cn && kn && !strcmp(cn,kn) ? Qtrue : Qfalse;
}
VALUE rb_obj_is_proc(VALUE value) {
    sp_RbVal v=sp_cext_rbval(value);
    return v.tag==SP_TAG_OBJ && (v.cls_id==SP_BUILTIN_PROC || v.cls_id==SP_BUILTIN_CURRY) ? Qtrue : Qfalse;
}
VALUE rb_obj_is_kind_of(VALUE value,VALUE klass) {
    sp_RbVal k=sp_cext_rbval(klass);
    if(k.tag!=SP_TAG_CLASS)rb_raise(rb_eTypeError,"class or module required");
    /* (the program's own is_a answers for a module extended onto the object) */
    if(sp_poly_is_a_hook_lib && k.cls_id!=SP_CLASS_BY_NAME &&
       sp_poly_is_a_hook_lib(sp_cext_rbval(value),(sp_Class){k.cls_id,NULL}))return Qtrue;
    return rb_class_inherited_p(rb_obj_class(value),klass)==Qtrue ? Qtrue : Qfalse;
}
extern sp_Class sp_builtin_superclass(sp_Class);
static sp_Class checked_class(VALUE v) {
    sp_RbVal value=sp_cext_rbval(v);
    if(value.tag!=SP_TAG_CLASS)rb_raise(rb_eTypeError,"class or module required");
    return sp_unbox_class(value);
}
VALUE rb_class_superclass(VALUE v) {
    sp_Class k=checked_class(v);
    return sp_cext_value(sp_box_class(k.cls_id>=0 ? sp_cext_superclass_fn(k) : sp_builtin_superclass(k)));
}
VALUE rb_mod_ancestors(VALUE v) {
    return sp_cext_value(sp_box_poly_array(sp_cext_ancestors_fn(checked_class(v))));
}
VALUE rb_class_inherited_p(VALUE a,VALUE b) {
    sp_RbVal x=sp_cext_rbval(a),y=sp_cext_rbval(b);
    if(x.tag!=SP_TAG_CLASS || y.tag!=SP_TAG_CLASS)rb_raise(rb_eTypeError,"compared with non class/module");
    if(!sp_class_cmp_fn)sp_raise_cls("RuntimeError","C extension class hook is missing");
    sp_RbVal order=sp_class_cmp_fn(x,y);
    return order.tag!=SP_TAG_INT ? Qnil : order.v.i<=0 ? Qtrue : Qfalse;
}
void rb_gc_mark_locations(const VALUE *start,const VALUE *end) {
    for(;start<end;start++)rb_gc_mark(*start);
}
extern sp_RbVal sp_poly_copy_as(sp_RbVal,int,int,int);
/* The program's copy hooks run with the extension lock released, as its other methods do. */
static VALUE copy_unlocked(VALUE v,int clone) {
    sp_RbVal from=sp_cext_rbval(v);
    cext_check_room();
    unsigned depth=sp_cext_lock_suspend();
    const int roots=sp_gc_nroots;
    jmp_buf frame;
    if(setjmp(frame)!=0){
        CextExit left=cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots=roots;
        sp_cext_lock_resume(depth);
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    SP_GC_ROOT_RBVAL(from);
    /* dup drops the singleton methods: its copy is of the class Ruby sees. */
    int seen=!clone && sp_cls_visible_fn && from.tag==SP_TAG_OBJ && from.cls_id>=0 ? sp_cls_visible_fn(from.cls_id) : -1;
    sp_RbVal copy=sp_poly_copy_as(from,clone,clone,seen);
    SP_GC_ROOT_RBVAL(copy);
    if(copy.tag==SP_TAG_OBJ && copy.v.p && copy.cls_id>=0 && sp_obj_is_data_fn && sp_obj_is_data_fn(copy.cls_id))
        (void)sp_cext_freeze(copy);
    sp_exc_disarm();
    sp_cext_lock_resume(depth);
    return sp_cext_value(copy);
}
VALUE rb_obj_dup(VALUE v) { return copy_unlocked(v,0); }
VALUE rb_obj_clone(VALUE v) { return copy_unlocked(v,1); }
VALUE rb_obj_freeze(VALUE value) { (void)sp_cext_freeze(sp_cext_rbval(value));return value; }
/* rb_path2class: a class of the program or a builtin by its full name */
VALUE rb_path2class(const char *path) {
    VALUE klass = sp_cext_value(find_class(path));
    if (NIL_P(klass)) rb_raise(rb_eArgError, "undefined class/module %s", path);
    return klass;
}
VALUE rb_path_to_class(VALUE path) { return rb_path2class(StringValueCStr(path)); }
VALUE rb_ary_each(VALUE ary) {
    if(!rb_block_given_p())return rb_funcall(ary,rb_intern("each"),0);
    for(long i=0;i<RARRAY_LEN(ary);i++)rb_yield(rb_ary_entry(ary,i));
    return ary;
}
VALUE rb_ary_delete(VALUE ary,VALUE item) {
    int matched;
    sp_RbVal removed=sp_cext_ary_delete(sp_cext_rbval(ary),sp_cext_rbval(item),&matched);
    if(!matched && current_block)return rb_yield(item);
    return sp_cext_value(removed);
}
void rb_gc(void) { sp_gc_collect_request(); }
/* A value kept for the rest of the run: one more registered root */
static VALUE *permanent;
static size_t permanent_n,permanent_cap;
void rb_gc_register_mark_object(VALUE value) {
    if(SPECIAL_CONST_P(value))return;
    if(permanent_n==permanent_cap) {
        size_t n=permanent_cap?permanent_cap*2:16;
        VALUE *next=realloc(permanent,n*sizeof(*next));
        if(!next)rb_raise(rb_eNoMemError,"C extension root allocation failed");
        for(size_t i=0;i<permanent_n;i++)rb_gc_unregister_address(&permanent[i]);
        permanent=next;permanent_cap=n;
        for(size_t i=0;i<permanent_n;i++)rb_gc_register_address(&permanent[i]);
    }
    permanent[permanent_n]=value;rb_gc_register_address(&permanent[permanent_n++]);
}
/* RB_OBJ_WRITE / RB_OBJ_WRITTEN: the store into a data object's struct, and
 * the write barrier a generational collector needs for it */
void sp_cext_obj_written(VALUE object,VALUE value) {
    (void)value;
    sp_RbVal r=sp_cext_rbval(object);
    if(r.tag==SP_TAG_OBJ && r.v.p)sp_gc_wb(r.v.p);
}
VALUE sp_cext_obj_write(VALUE object,VALUE *slot,VALUE value) {
    *slot=value;sp_cext_obj_written(object,value);return value;
}
void rb_memerror(void) { rb_raise(rb_eNoMemError,"failed to allocate memory"); }
void ruby_malloc_size_overflow(size_t count,size_t size) {
    rb_raise(rb_eArgError,"malloc: possible integer overflow (%zu*%zu)",count,size);
}
void *ruby_xmalloc(size_t size) {
    void *p=malloc(size?size:1);
    if(!p)rb_memerror();
    return p;
}
double ruby_strtod(const char *text, char **end) {
    const char *p=text;
    while(rb_isspace(*p))p++;
    if(*p=='+' || *p=='-')p++;
    if(*p=='.')p++;
    if(*p>='0' && *p<='9')return strtod(text,end);
    if(end)*end=(char *)text;
    return 0.0;
}
char *ruby_strdup(const char *text) {
    size_t length=strlen(text)+1;
    char *copy=ruby_xmalloc(length);
    memcpy(copy,text,length);return copy;
}
static size_t allocation_size(size_t count,size_t size) {
    if(size && count>SIZE_MAX/size)rb_raise(rb_eArgError,"integer overflow: %zu * %zu > %zu",count,size,SIZE_MAX);
    return count*size;
}
void *ruby_xmalloc2(size_t count,size_t size) {
    return ruby_xmalloc(allocation_size(count,size));
}
void *ruby_xcalloc(size_t count,size_t size) {
    size_t bytes=allocation_size(count,size);
    void *p=calloc(1,bytes?bytes:1);
    if(!p)rb_memerror();
    return p;
}
void *ruby_xrealloc(void *pointer,size_t size) {
    void *p=realloc(pointer,size?size:1);
    if(!p)rb_memerror();
    return p;
}
void *ruby_xrealloc2(void *pointer,size_t count,size_t size) {
    return ruby_xrealloc(pointer,allocation_size(count,size));
}
ID rb_sym2id(VALUE symbol) {
    Check_Type(symbol,T_SYMBOL);
    return SYM2ID(symbol);
}
VALUE rb_id2sym(ID id) { return ID2SYM(id); }
VALUE rb_id2str(ID id) { return rb_sym2str(ID2SYM(id)); }
VALUE rb_sym2str(VALUE symbol) {
    if(!SYMBOL_P(symbol))rb_raise(rb_eTypeError,"expected a Symbol");
    return sp_cext_value(sp_cext_sym2str((sp_sym)SYM2ID(symbol)));
}
VALUE rb_str_format(int argc, const VALUE *argv, VALUE fmt) {
    VALUE args = rb_ary_new_from_values(argc, argv);
    fmt = rb_str_to_str(fmt);
    sp_RbVal values = sp_cext_rbval(args);
    return sp_cext_value(call_ruby_unlocked(CEXT_STR_FORMAT, NULL, sp_cext_rbval(fmt), 1, &values, NULL, NULL));
}
VALUE rb_str_plus(VALUE a,VALUE b) { return sp_cext_value(sp_cext_str_plus(sp_cext_rbval(a),sp_cext_rbval(b))); }
int rb_str_cmp(VALUE a,VALUE b) { return sp_str_cmp_bytes(RSTRING_PTR(a),RSTRING_PTR(b)); }
extern sp_bool sp_poly_str_eq_other(sp_RbVal,sp_RbVal);
static sp_bool str_equal_other_unlocked(sp_RbVal a,sp_RbVal b) {
    cext_check_room();
    unsigned depth=sp_cext_lock_suspend();
    const int roots=sp_gc_nroots;
    jmp_buf frame;
    if(setjmp(frame)!=0){
        CextExit left=cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots=roots;
        sp_cext_lock_resume(depth);
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    sp_bool eq=sp_poly_str_eq_other(a,b);
    sp_exc_disarm(); sp_gc_nroots=roots;
    sp_cext_lock_resume(depth);
    return eq;
}
VALUE rb_str_equal(VALUE a,VALUE b) {
    if(a==b)return Qtrue;
    sp_RbVal ra=sp_cext_rbval(a), rb=sp_cext_rbval(b);
    if(sp_rbval_is_string(ra) && sp_rbval_is_string(rb)){
        const char *sa=sp_rbval_string_bytes(ra), *sb=sp_rbval_string_bytes(rb);
        return sp_str_eq(sa ? sa : sp_str_empty, sb ? sb : sp_str_empty) ? Qtrue : Qfalse;
    }
    if(!sp_rbval_is_string(ra))return Qfalse;
    return str_equal_other_unlocked(ra,rb) ? Qtrue : Qfalse;
}
int rb_proc_arity(VALUE proc) {
    sp_RbVal r=sp_cext_rbval(proc);
    if(r.tag!=SP_TAG_OBJ || r.cls_id!=SP_BUILTIN_PROC || !r.v.p)rb_raise(rb_eTypeError,"expected a Proc");
    return (int)sp_proc_arity((sp_Proc *)r.v.p);
}
void rb_ext_ractor_safe(bool safe) { (void)safe; }
/* StringValue's conversion: what to_str answered (Qundef when the object has
 * no to_str), checked as CRuby's rb_string_value checks it */
VALUE sp_cext_convert_must(VALUE value,int type,const char *tname,const char *method,VALUE converted) {
    if(converted==Qundef) {
        const char *name=value==Qnil ? "nil" : value==Qtrue ? "true" : value==Qfalse ? "false" : rb_class2name(rb_obj_class(value));
        int implicit=!strcmp(method,"to_int") || !strcmp(method,"to_ary") || !strcmp(method,"to_str") ||
                     !strcmp(method,"to_sym") || !strcmp(method,"to_hash") || !strcmp(method,"to_proc") || !strcmp(method,"to_io");
        rb_raise(rb_eTypeError,implicit ? "no implicit conversion of %s into %s" : "can't convert %s into %s",name,tname);
    }
    if(rb_type(converted)==type)return converted;
    const char *name=rb_class2name(rb_obj_class(value));
    rb_raise(rb_eTypeError,"can't convert %s to %s (%s#%s gives %s)",name,tname,name,method,rb_class2name(rb_obj_class(converted)));
}
VALUE sp_cext_check_convert(VALUE value,int type,const char *tname,const char *method,VALUE converted) {
    return NIL_P(converted) ? Qnil : sp_cext_convert_must(value,type,tname,method,converted);
}
VALUE rb_any_to_s(VALUE value) {
    sp_RbVal v=sp_cext_rbval(value);
    void *identity=v.tag==SP_TAG_OBJ ? v.v.p : (void *)value;
    const char *text=sp_sprintf("#<%s:%p>",rb_obj_classname(value),identity);
    SP_GC_ROOT_STR(text);
    return rb_utf8_str_new_cstr(text);
}
VALUE sp_cext_obj_as_string(VALUE value,VALUE converted) {
    return rb_type(converted)==T_STRING ? converted : rb_any_to_s(value);
}
VALUE sp_cext_to_str(VALUE value,VALUE converted) {
    const char *name=type_word(value);
    if(converted==Qundef)rb_raise(rb_eTypeError,"no implicit conversion of %s into String",name);
    if(rb_type(converted)!=T_STRING)
        rb_raise(rb_eTypeError,"can't convert %s to String (%s#to_str gives %s)",name,name,rb_class2name(rb_obj_class(converted)));
    return converted;
}
void rb_check_arity(int argc,int min,int max) {
    if(argc<min || (max!=UNLIMITED_ARGUMENTS && argc>max))rb_error_arity(argc,min,max);
}
/* CRuby's checked send (rb_check_funcall): Qundef says there is no method to
 * call, and an error raised inside the method goes on */
struct checked_send { VALUE value; ID method; int argc; VALUE args[2]; };
static VALUE checked_call(VALUE data) {
    struct checked_send *c=(struct checked_send *)data;
    return rb_funcallv(c->value,c->method,c->argc,c->args);
}
static int conversion_there(VALUE value,ID method);
static VALUE checked_missing(VALUE data,VALUE error) {
    struct checked_send *c=(struct checked_send *)data;
    if(!strcmp(rb_obj_classname(error),"NoMethodError") &&
       rb_funcall(error,rb_intern("name"),0)==ID2SYM(c->method) &&
       rb_funcall(error,rb_intern("receiver"),0)==c->value) {
        /* out of a method that is there, the class's or the object's own, the
         * error was raised inside it, by a `super` with no parent method too */
        if(!sp_cext_super_error(error) && (c->argc || !conversion_there(c->value,c->method)))return Qundef;
    }
    rb_exc_raise(error);
}
static VALUE one_argument(VALUE data,VALUE error) {
    struct checked_send *c=(struct checked_send *)data;
    VALUE said=rb_funcall(error,rb_intern("message"),0);
    if(!strstr(StringValueCStr(said),"(given 2, expected 1)"))rb_exc_raise(error);
    c->argc=1;
    return checked_call(data);
}
static VALUE checked_send(struct checked_send *c) {
    return rb_rescue2(checked_call,(VALUE)c,checked_missing,(VALUE)c,rb_eStandardError,(VALUE)0);
}
/* the Method of a hook that the object's class has in place of Kernel's, else
 * nil; nil too where the lookup fails, as with a `method` of the program's own */
static VALUE hook_lookup(VALUE data) {
    struct checked_send *c=(struct checked_send *)data;
    VALUE m=rb_funcall(c->value,rb_intern("method"),1,c->args[0]);
    return rb_funcall(m,rb_intern("owner"),0)==rb_mKernel ? Qnil : m;
}
static VALUE hook_none(VALUE data,VALUE error) { (void)data; (void)error; return Qnil; }
static VALUE own_hook(VALUE value,const char *name) {
    struct checked_send c={value,0,0,{ID2SYM(rb_intern(name)),Qnil}};
    return rb_rescue2(hook_lookup,(VALUE)&c,hook_none,(VALUE)&c,rb_eStandardError,(VALUE)0);
}
/* the methods of the object's own, from a singleton_methods that is Kernel's */
static VALUE own_methods(VALUE value) { return rb_funcall(value,rb_intern("singleton_methods"),0); }
/* Has the class a method of the name, private too, or the object itself? (A
 * builtin value or class takes none of its own.) */
static int conversion_there(VALUE value,ID method) {
    VALUE klass=rb_obj_class(value), sym=ID2SYM(method);
    if(RTEST(rb_funcall(klass,rb_intern("method_defined?"),1,sym)) ||
       RTEST(rb_funcall(klass,rb_intern("private_method_defined?"),1,sym)))return 1;
    sp_RbVal v=sp_cext_rbval(value);
    if((v.tag!=SP_TAG_OBJ && v.tag!=SP_TAG_CLASS) || v.cls_id<0 || rb_obj_is_kind_of(value,rb_cObject)!=Qtrue ||
       !NIL_P(own_hook(value,"singleton_methods")))return 0;
    VALUE own=rb_rescue2(own_methods,value,hook_none,value,rb_eStandardError,rb_eNotImpError,(VALUE)0);
    for(long i=0;!NIL_P(own) && i<RARRAY_LEN(own);i++)if(rb_ary_entry(own,i)==sym)return 1;
    return 0;
}
/* A to_str or to_s as CRuby converts with it: a respond_to? of the class's own
 * that answers false stops it, and so does such a respond_to_missing? where
 * there is no method; else the method, private too, or method_missing */
static VALUE checked_conversion(VALUE value,ID method) {
    VALUE sym=ID2SYM(method), hook=Qnil;
    struct checked_send ask={value,rb_intern("respond_to?"),2,{sym,Qtrue}};
    int object=rb_obj_is_kind_of(value,rb_cObject)==Qtrue;
    if(object)hook=own_hook(value,"respond_to?");
    else {
        /* a BasicObject has a respond_to? only where its class defines one,
         * and no `method` to ask the arity of: a hook that takes one argument
         * says so when handed two */
        VALUE klass=rb_obj_class(value), name=ID2SYM(ask.method);
        if(RTEST(rb_funcall(klass,rb_intern("method_defined?"),1,name)) ||
           RTEST(rb_funcall(klass,rb_intern("private_method_defined?"),1,name))) {
            VALUE answer=rb_rescue2(checked_call,(VALUE)&ask,one_argument,(VALUE)&ask,rb_eArgError,(VALUE)0);
            if(!RTEST(answer))return Qundef;
        }
    }
    /* the arity says how many to hand it: an ArgumentError from inside the
     * hook goes on */
    if(!NIL_P(hook)) {
        if(rb_funcall(hook,rb_intern("arity"),0)==INT2FIX(1))ask.argc=1;
        if(!RTEST(checked_send(&ask)))return Qundef;
    }
    /* a respond_to_missing? of the class's own is asked only where there is no
     * method, and its no stops the conversion. Kernel's respond_to? does both;
     * past a respond_to? of the class's own, the class is asked. */
    if(object && !NIL_P(own_hook(value,"respond_to_missing?"))) {
        if(NIL_P(hook)) {
            if(!RTEST(rb_funcall(value,rb_intern("respond_to?"),2,sym,Qtrue)) &&
             !RTEST(rb_funcall(value,rb_intern("respond_to_missing?"),2,sym,Qtrue)))return Qundef;
        } else if(!conversion_there(value,method) &&
                  !RTEST(rb_funcall(value,rb_intern("respond_to_missing?"),2,sym,Qtrue)))return Qundef;
    }
    struct checked_send convert={value,method,0,{Qnil,Qnil}};
    return checked_send(&convert);
}
/* rb_check_funcall: Qundef only where there is no such method. The lookup binds
 * Kernel's and Module's own methods, so one that the program defines over them
 * is not called. The stubs are the recorder's (CHECKED_STUBS). */
struct checked_funcall { VALUE value, klass; ID method; int argc; const VALUE *argv; int told, hooked; };
static VALUE funcall_sent(VALUE data) {
    struct checked_funcall *c=(struct checked_funcall *)data;
    return rb_funcallv(c->value,c->method,c->argc,c->argv);
}
static int funcall_own(VALUE value,VALUE sym) {
    return RTEST(dispatch(4,"::Object === r && ::Kernel.instance_method(:singleton_methods).bind_call(r).include?(a0)\nrescue ::NoMethodError\nfalse",value,1,&sym,NULL));
}
static int funcall_defines(VALUE klass,VALUE sym,VALUE inherit) {
    VALUE args[]={sym,inherit};
    return RTEST(dispatch(4,"::Module.instance_method(:method_defined?).bind_call(r, a0, a1) || ::Module.instance_method(:private_method_defined?).bind_call(r, a0, a1)",klass,2,args,NULL));
}
/* a hook of the object or of its class in place of the default one */
static int funcall_hook(struct checked_funcall *c,const char *name) {
    VALUE sym=ID2SYM(rb_intern(name));
    if(funcall_own(c->value,sym))return 1;
    VALUE list=dispatch(4,"::Module.instance_method(:ancestors).bind_call(r)",c->klass,0,NULL,NULL);
    for(long i=0;i<RARRAY_LEN(list);i++) {
        VALUE owner=rb_ary_entry(list,i);
        const char *known=rb_class2name(owner);
        if(!strcmp(known,"Kernel") || !strcmp(known,"BasicObject"))return 0;
        if(strcmp(known,"Exception") && funcall_defines(owner,sym,Qfalse))return 1; /* (Exception's do as the default ones) */
    }
    return 0;
}
/* A NoMethodError out of a method_missing goes on where the object said that it
 * responds. With no method_missing, the send's own error for the name is the miss. */
static VALUE funcall_missing(VALUE data,VALUE error) {
    struct checked_funcall *c=(struct checked_funcall *)data;
    int miss=c->hooked ? !c->told : !sp_cext_super_error(error) &&
        rb_funcall(error,rb_intern("name"),0)==ID2SYM(c->method) &&
        rb_funcall(error,rb_intern("receiver"),0)==c->value;
    if(miss && !c->hooked) {
        VALUE said=rb_funcall(error,rb_intern("message"),0);
        miss=!strncmp(StringValueCStr(said),"undefined method ",17);
    }
    if(!miss)rb_exc_raise(error);
    return Qundef;
}
VALUE rb_check_funcall(VALUE value,ID method,int argc,const VALUE *argv) {
    VALUE sym=ID2SYM(method), query[]={sym,Qtrue};
    struct checked_funcall call={value,rb_obj_class(value),method,argc,argv,0,0};
    int object=funcall_defines(call.klass,ID2SYM(rb_intern("instance_variable_get")),Qtrue);
    if(funcall_hook(&call,"respond_to?")) {
        struct checked_send ask={value,rb_intern("respond_to?"),2,{sym,Qtrue}};
        VALUE answer;
        if(!object || funcall_hook(&call,"method")) /* no Method to ask the arity of: a hook that takes one argument says so */
            answer=rb_rescue2(checked_call,(VALUE)&ask,one_argument,(VALUE)&ask,rb_eArgError,(VALUE)0);
        else {
            long count=NUM2LONG(dispatch(4,"r.method(:respond_to?).arity",value,0,NULL,NULL));
            if(count>2)rb_raise(rb_eArgError,"respond_to? must accept 1 or 2 arguments (requires %ld)",count);
            if(count==1)ask.argc=1;
            answer=checked_call((VALUE)&ask);
        }
        if(!RTEST(answer))return Qundef;
        call.told=1;
    }
    int asked=funcall_hook(&call,"respond_to_missing?");
    if((asked || !object) && (funcall_defines(call.klass,sym,Qtrue) || funcall_own(value,sym)))return funcall_sent((VALUE)&call);
    call.hooked=funcall_hook(&call,"method_missing");
    /* Kernel's respond_to? finds the object's own methods too, and runs its respond_to_missing? */
    int responds=object ? RTEST(dispatch(4,"::Object === r && ::Kernel.instance_method(:respond_to?).bind_call(r, a0, a1)",value,2,query,NULL)) :
        asked && RTEST(rb_funcall(value,rb_intern("respond_to_missing?"),2,sym,Qtrue));
    if(!asked && responds)return funcall_sent((VALUE)&call);
    if(asked && responds)call.told=1;
    else if(asked && call.hooked)return Qundef;
    return rb_rescue2(funcall_sent,(VALUE)&call,funcall_missing,(VALUE)&call,sp_cext_no_method_error(),(VALUE)0);
}
VALUE rb_str_to_str(VALUE v) {
    if(RB_TYPE_P(v,T_STRING))return v;
    return sp_cext_to_str(v,checked_conversion(v,rb_intern("to_str")));
}
VALUE rb_String(VALUE v) {
    if(RB_TYPE_P(v,T_STRING))return v;
    VALUE s=checked_conversion(v,rb_intern("to_str"));
    if(s!=Qundef && !NIL_P(s))return sp_cext_to_str(v,s);
    s=checked_conversion(v,rb_intern("to_s"));
    if(s!=Qundef && RB_TYPE_P(s,T_STRING))return s;
    const char *name=rb_obj_classname(v);
    if(s==Qundef)rb_raise(rb_eTypeError,"can't convert %s into String",name);
    rb_raise(rb_eTypeError,"can't convert %s to String (%s#to_s gives %s)",name,name,rb_obj_classname(s));
}
/* rb_scan_args: leading mandatory and optional counts, a rest `*`, trailing
 * mandatory, `:` for keywords (taken as a trailing Hash) and `&` for the
 * block, as CRuby's format reads */
int rb_scan_args(int argc,const VALUE *argv,const char *fmt,...) {
    const char *p=fmt;
    int lead=0,opt=0,rest=0,trail=0,kw=0,blk=0;
    if(*p>='0' && *p<='9')lead=*p++-'0';
    if(*p>='0' && *p<='9')opt=*p++-'0';
    if(*p=='*') { rest=1;p++; }
    if(*p>='0' && *p<='9')trail=*p++-'0';
    if(*p==':') { kw=1;p++; }
    if(*p=='&') { blk=1;p++; }
    if(*p)rb_raise(rb_eNotImpError,"rb_scan_args format \"%s\" is not supported",fmt);
    VALUE keywords=Qnil;
    if(kw && argc>lead+trail && rb_type(argv[argc-1])==T_HASH) { keywords=argv[argc-1];argc--; }
    int min=lead+trail;
    rb_check_arity(argc,min,rest ? UNLIMITED_ARGUMENTS : min+opt);
    va_list ap;va_start(ap,fmt);
    int i=0;
    for(int k=0;k<lead;k++) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=argv[i];i++; }
    int avail=argc-min;
    for(int k=0;k<opt;k++) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=k<avail?argv[i]:Qnil;if(k<avail)i++; }
    if(rest) {
        VALUE *v=va_arg(ap,VALUE *);
        int n=argc-i-trail;
        VALUE list=rb_ary_new_from_values(n,n?argv+i:NULL);
        i+=n;if(v)*v=list;
    }
    for(int k=0;k<trail;k++) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=argv[i];i++; }
    if(kw) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=keywords; }
    if(blk) { VALUE *v=va_arg(ap,VALUE *);if(v)*v=rb_block_given_p()?rb_block_proc():Qnil; }
    va_end(ap);
    return argc;
}
VALUE rb_range_beg_len(VALUE range,long *begp,long *lenp,long len,int err) {
    VALUE b,e;int excl;
    if(!rb_range_values(range,&b,&e,&excl))return Qfalse;
    long beg=NIL_P(b) ? 0 : NUM2LONG(b);
    long end=NIL_P(e) ? -1 : NUM2LONG(e);
    if(NIL_P(e))excl=0;
    long origbeg=beg,origend=end;
    if(beg<0) { beg+=len;if(beg<0)goto out_of_range; }
    if(end<0)end+=len;
    if(!excl && end<LONG_MAX)end++;   /* (CRuby's end++ overflows at LONG_MAX; len clamps it below) */
    if(err==0 || err==2) {
        if(beg>len)goto out_of_range;
        if(end>len)end=len;
    }
    len=end-beg;if(len<0)len=0;
    *begp=beg;*lenp=len;
    return Qtrue;
out_of_range:
    if(err)rb_raise(rb_eRangeError,"%ld..%s%ld out of range",origbeg,excl?".":"",origend);
    return Qnil;
}
int rb_type(VALUE value) {
    sp_RbVal v = sp_cext_held_value(value);
    if (v.tag == SP_TAG_INT && v.cls_id) return T_BIGNUM;
    if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_cext_package_data_fn && sp_cext_package_data_fn(v.cls_id))
        return T_DATA;
    return sp_cext_type(v, sp_cext_data_class_fn);
}
/* CRuby's builtin_types names for Check_Type's message */
static const char *type_name(int type) {
    switch(type) {
    case T_NIL: return "nil"; case T_OBJECT: return "Object"; case T_CLASS: return "Class";
    case T_MODULE: return "Module"; case T_FLOAT: return "Float"; case T_STRING: return "String";
    case T_REGEXP: return "Regexp"; case T_ARRAY: return "Array"; case T_FIXNUM: return "Integer";
    case T_HASH: return "Hash"; case T_STRUCT: return "Struct"; case T_BIGNUM: return "Integer";
    case T_FILE: return "File"; case T_TRUE: return "true"; case T_FALSE: return "false";
    case T_SYMBOL: return "Symbol"; case T_DATA: return "Data"; case T_MATCH: return "MatchData";
    case T_RATIONAL: return "Rational"; case T_COMPLEX: return "Complex";
    default: return "unknown";
    }
}
void rb_check_type(VALUE value,int type) {
    sp_RbVal object=sp_cext_rbval(value);
    if(type==T_STRING && sp_rbval_is_string(object))return;
    if(type==T_ARRAY && object.tag==SP_TAG_OBJ && object.cls_id==SP_BUILTIN_POLY_ARRAY)return;
    int actual=rb_type(value);
    /* an Array the analysis did not widen, or a String or Array subclass:
     * C could not use it as one */
    if(actual==type && (type==T_STRING || type==T_ARRAY))rb_raise(rb_eTypeError,"unexpected C extension argument type");
    if(actual==type)return;
    const char *name=type_word(value);
    rb_raise(rb_eTypeError,"wrong argument type %s (expected %s)",name,type_name(type));
}
extern sp_RbVal sp_kernel_Integer_val(sp_RbVal,sp_int,int);
static VALUE try_to_int(VALUE v) { return rb_funcall(v,rb_intern("to_int"),0); }
VALUE rb_Integer(VALUE v) {
    if(RB_TYPE_P(v,T_OBJECT)) {
        if(rb_obj_respond_to(v,rb_intern("to_int"),1)) {
            int state;
            VALUE saved=rb_errinfo();
            VALUE n=rb_protect(try_to_int,v,&state);
            if(state)rb_set_errinfo(saved);
            else if(FIXNUM_P(n) || RB_TYPE_P(n,T_BIGNUM))return n;
        }
        VALUE s=rb_check_convert_type(v,T_STRING,"String","to_str");
        if(!NIL_P(s))v=s;
        else if(rb_obj_respond_to(v,rb_intern("to_i"),1)) {
            VALUE n=rb_funcall(v,rb_intern("to_i"),0);
            if(FIXNUM_P(n) || RB_TYPE_P(n,T_BIGNUM))return n;
            const char *name=rb_obj_classname(v);
            rb_raise(rb_eTypeError,"can't convert %s to Integer (%s#to_i gives %s)",name,name,rb_obj_classname(n));
        } else rb_raise(rb_eTypeError,"can't convert %s into Integer",rb_obj_classname(v));
    }
    return sp_cext_value(sp_kernel_Integer_val(integer_part(v),0,1));
}
VALUE rb_ll2inum(long long number) { return sp_cext_value(sp_box_int(number)); }
extern sp_Time sp_timev_at_sec(sp_RbVal);
extern int64_t sp_time_zone_val_off(sp_RbVal, int *);
extern sp_Time sp_timev_add_sub_unit(sp_Time, sp_RbVal, int64_t);
/* A Rational that sp_timev_add_sub_unit would read through a double, floored */
static sp_RbVal whole_nanoseconds(sp_RbVal v) {
    if (v.tag != SP_TAG_OBJ || !v.v.p) return v;
    if (v.cls_id == SP_BUILTIN_RATIONAL) {
        sp_Rational r = *(sp_Rational *)v.v.p;
        if (r.den <= INT64_MAX / 1000000000) return v;
        return sp_box_int(r.num / r.den - (r.num % r.den < 0));
    }
    if (v.cls_id != SP_BUILTIN_BIG_RATIONAL) return v;
    SP_GC_ROOT_RBVAL(v);
    sp_BigRational *r = v.v.p;
    return sp_box_bigint(sp_bigint_div(r->num, r->den));
}
VALUE rb_time_num_new(VALUE seconds, VALUE offset) {
    sp_RbVal sec = sp_cext_rbval(seconds);
    sp_Time time;
    /* (as CRuby's rb_time_magnify: an object's own #* gives the nanoseconds) */
    if (sec.tag == SP_TAG_OBJ && sec.cls_id >= 0) {
        VALUE scale = INT2FIX(1000000000);
        sec = sp_cext_rbval(dispatch(0, "*", seconds, 1, &scale, NULL));
        time = sp_timev_add_sub_unit(sp_timev_at_sec(sp_box_int(0)), whole_nanoseconds(sec), 1000000000);
    } else time = sp_timev_at_sec(sec);
    if (offset == Qundef) time = sp_timev_utc(time);
    else if (!NIL_P(offset)) {
        int utc;
        int64_t off = sp_time_zone_val_off(sp_cext_rbval(offset), &utc);
        time = utc ? sp_timev_utc(time) : sp_timev_in_zone_i(time, off);
    }
    return sp_cext_value(sp_box_timev(time));
}
VALUE rb_float_new(double number) { return sp_cext_value(sp_box_float(number)); }
/* the extension is about to write the bytes: what was cached of them is dropped now */
static inline void cext_mark_str_ext_writable(sp_String *s) {
    sp_str_hdr *h=(sp_str_hdr *)sp_fd_base(s->data);
#ifdef SP_THREADS
    SP_ATOMIC_FETCH_OR(&h->size,SP_STR_SIZE_EXT_WRITABLE,__ATOMIC_RELEASE);
#else
    h->size|=SP_STR_SIZE_EXT_WRITABLE;
#endif
}
static sp_String *cext_str_alloc(const char *s,long len,long cap_hint,int binary) {
    if(len<0)rb_raise(rb_eArgError,"negative string size");
    uint64_t max_u64=(uint64_t)(SIZE_MAX-sizeof(sp_String)-SP_FD_OVH-16)/2;
    if(max_u64>(uint64_t)(INT64_MAX/2-64))max_u64=(uint64_t)(INT64_MAX/2-64);
    size_t max_len=(size_t)max_u64;
    if((size_t)len>max_len)rb_raise(rb_eArgError,"string size too large");
    if(cap_hint<len)cap_hint=len;
    if((size_t)cap_hint>max_len)rb_raise(rb_eArgError,"string size too big");
    int64_t cap=(int64_t)cap_hint*2+16;
    size_t inline_sz=sizeof(sp_String)+SP_FD_OVH+(size_t)cap;
    if(inline_sz<=SP_FD_INLINE_MAX) {
        char tmp[SP_FD_INLINE_MAX];
        if(len && s)memcpy(tmp,s,(size_t)len);
        sp_String *str=(sp_String *)sp_gc_alloc(inline_sz,NULL,NULL);
        char *data=sp_fd_setup((char *)(str+1));
        if(len) {
            if(s)memcpy(data,tmp,(size_t)len);
            else memset(data,0,(size_t)len);
        }
        data[len]=0;
        str->len=len;str->cap=cap;str->data=data;str->binary=(unsigned)(binary!=0);
        sp_fd_own(str);
        if(!s)cext_mark_str_ext_writable(str);
        sp_fd_publish(str);
        return str;
    }
    char *raw=sp_fd_alloc(SP_FD_OVH+(size_t)cap);
    if(!raw)rb_raise(rb_eNoMemError,"string allocation failed");
    char *data=sp_fd_setup(raw);
    if(len) {
        if(s)memcpy(data,s,(size_t)len);
        else memset(data,0,(size_t)len);
    }
    data[len]=0;
    sp_String *str=(sp_String *)sp_gc_alloc(sizeof(sp_String),sp_String_fin,NULL);
    str->len=len;str->cap=cap;str->data=data;str->binary=(unsigned)(binary!=0);
    sp_fd_own(str);
    {
        sp_gc_hdr *h=(sp_gc_hdr *)((char *)str-sizeof(sp_gc_hdr));
        h->size+=(size_t)str->cap+SP_FD_OVH;
        sp_gc_bytes_add((size_t)str->cap+SP_FD_OVH);
    }
    if(!s)cext_mark_str_ext_writable(str);
    sp_fd_publish(str);
    return str;
}
static VALUE cext_str_new(const char *s,long len,int binary) {
    return sp_cext_value(sp_box_obj(cext_str_alloc(s,len,len,binary),SP_BUILTIN_STRBUF));
}
VALUE rb_str_new(const char *s,long len) { return cext_str_new(s,len,1); }
VALUE rb_str_tmp_new(long len) {
    if(len<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    return rb_str_new(NULL,len);
}
VALUE rb_str_new_cstr(const char *s) { return rb_str_new(s,(long)strlen(s)); }
void ruby_xfree(void *pointer) { free(pointer); }
void *sp_cext_allocv(volatile VALUE *handle,size_t size,size_t count) {
    size_t alignment=_Alignof(max_align_t);
    if(size && count>((size_t)LONG_MAX-alignment)/size)rb_raise(rb_eArgError,"temporary allocation too large");
    /* The handle is pinned by the invocation arena even when C unwinds
     * through a Ruby exception before an explicit cleanup operation. */
    *handle=rb_str_new(NULL,(long)(size*count+alignment));
    uintptr_t pointer=(uintptr_t)RSTRING_PTR(*handle);
    return (void *)((pointer+alignment-1)/alignment*alignment);
}
void *rb_alloc_tmp_buffer(volatile VALUE *handle,long length) {
    if(length<0)rb_raise(rb_eArgError,"negative buffer size (or size too big)");
    return sp_cext_allocv(handle,1,(size_t)length);
}
void *rb_alloc_tmp_buffer_with_count(volatile VALUE *handle,size_t length,size_t count) {
    (void)count;
    return sp_cext_allocv(handle,1,length);
}
void rb_free_tmp_buffer(volatile VALUE *handle) { *handle=Qfalse; }
/* The UTF-16 pair is present for rb_enc_find_index only. */
static sp_String *string(VALUE value);
struct sp_cext_encoding { int binary; int index; const char *name; };
static struct sp_cext_encoding ascii8bit={1,0,"ASCII-8BIT"}, utf8={0,1,"UTF-8"}, usascii={0,2,"US-ASCII"},
    utf16le={0,100,"UTF-16LE"}, utf16be={0,101,"UTF-16BE"};
static rb_encoding *const encodings[]={&ascii8bit,&utf8,&usascii,&utf16le,&utf16be,NULL};
rb_encoding *rb_ascii8bit_encoding(void) { return &ascii8bit; }
rb_encoding *rb_utf8_encoding(void) { return &utf8; }
rb_encoding *rb_usascii_encoding(void) { return &usascii; }
int rb_ascii8bit_encindex(void) { return ascii8bit.index; }
int rb_utf8_encindex(void) { return utf8.index; }
int rb_usascii_encindex(void) { return usascii.index; }
extern const char *sp_encoding_canon_name(const char *);
static rb_encoding *default_encoding(const char *name) {
    if (!name) return NULL;
    rb_encoding *enc = rb_enc_from_index(rb_enc_find_index(name));
    if (!enc) rb_raise(rb_eNotImpError, "unsupported C extension encoding: %s", name);
    return enc;
}
rb_encoding *rb_default_internal_encoding(void) {
    sp_RbVal v = sp_encoding_default_internal();
    return v.tag == SP_TAG_NIL ? NULL : default_encoding(v.v.s);
}
rb_encoding *rb_default_external_encoding(void) { return default_encoding(sp_encoding_default_external().v.s); }
rb_encoding *rb_locale_encoding(void) { return default_encoding(sp_encoding_canon_name("locale")); }
rb_encoding *rb_filesystem_encoding(void) { return default_encoding(sp_encoding_canon_name("filesystem")); }
VALUE rb_enc_default_internal(void) { return sp_cext_value(sp_encoding_default_internal()); }
VALUE rb_enc_default_external(void) { return sp_cext_value(sp_encoding_default_external()); }
int rb_enc_to_index(rb_encoding *encoding) { return encoding ? encoding->index : -1; }
rb_encoding *rb_enc_from_index(int index) {
    for(int i=0;encodings[i];i++)if(encodings[i]->index==index)return encodings[i];
    return NULL;
}
rb_encoding *rb_enc_find(const char *name) { return rb_enc_from_index(rb_enc_find_index(name)); }
int rb_enc_find_index(const char *name) {
    for(int i=0;encodings[i];i++)if(!strcasecmp(encodings[i]->name,name))return encodings[i]->index;
    if(!strcasecmp(name,"BINARY"))return ascii8bit.index;
    return -1;
}
rb_encoding *rb_enc_get(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(!sp_rbval_is_string(r))rb_raise(rb_eTypeError,"expected a String");
    int mode=sp_str_encoding_mode_of(sp_rbval_string_bytes(r));
    return mode==SP_STR_BINARY ? &ascii8bit : mode==SP_STR_US_ASCII ? &usascii : &utf8;
}
extern sp_RbVal sp_encoding_compatible(sp_RbVal,sp_RbVal);
rb_encoding *rb_enc_compatible(VALUE a,VALUE b) {
    sp_RbVal enc=sp_encoding_compatible(sp_cext_rbval(a),sp_cext_rbval(b));
    if(enc.tag!=SP_TAG_ENCODING)return NULL;
    return rb_enc_from_index(rb_enc_find_index(enc.v.s));
}
rb_encoding *rb_enc_check(VALUE a,VALUE b) {
    rb_encoding *enc=rb_enc_compatible(a,b);
    if(enc)return enc;
    rb_encoding *left=rb_enc_compatible(a,a), *right=rb_enc_compatible(b,b);
    if(!left || !right)rb_raise(rb_eTypeError,"expected an object with an encoding");
    const char *first=left==&ascii8bit ? "BINARY (ASCII-8BIT)" : left->name;
    const char *second=right==&ascii8bit ? "BINARY (ASCII-8BIT)" : right->name;
    sp_raise_cls("Encoding::CompatibilityError",sp_sprintf("incompatible character encodings: %s and %s",first,second));
}
int rb_enc_get_index(VALUE value) { return rb_enc_get(value)->index; }
VALUE rb_obj_encoding(VALUE value) {
    sp_RbVal v=sp_cext_rbval(value);
    if(v.tag==SP_TAG_ENCODING)return value;
    const char *name=sp_cext_encoding_name(v);
    if(!name)rb_raise(rb_eTypeError,"unknown encoding");
    sp_RbVal enc={SP_TAG_ENCODING,0,{.s=name}};
    return sp_cext_value(enc);
}
VALUE rb_enc_from_encoding(rb_encoding *encoding) {
    if(!encoding)return Qnil;
    sp_RbVal v={SP_TAG_ENCODING,0,{.s=encoding->name}};
    return sp_cext_value(v);
}
static rb_encoding *encoding_of(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    const char *name=r.tag==SP_TAG_ENCODING ? r.v.s : sp_rbval_string_bytes(r);
    if(name) {
        int index=rb_enc_find_index(name);
        if(index>=0)return rb_enc_from_index(index);
    }
    rb_raise(rb_eArgError,"unknown encoding name");
}
/* A copy in the encoding, as String#encode makes it. */
extern const char *sp_str_encode(const char *,int,sp_RbVal,sp_RbVal,sp_RbVal,sp_RbVal,sp_RbVal);
static VALUE string_in_encoding(VALUE value,rb_encoding *to) {
    if(to!=&ascii8bit && to!=&utf8)rb_raise(rb_eNotImpError,"converting a String to %s is not supported",to->name);
    const char *bytes=RSTRING_PTR(value);
    sp_RbVal none=sp_box_nil(),name={SP_TAG_ENCODING,0,{.s=to->name}};
    if(rb_enc_get(value)!=to)bytes=sp_str_encode(bytes,1,name,none,none,none,none);
    SP_GC_ROOT_STR(bytes);
    return cext_str_new(bytes,(long)sp_str_byte_len(bytes),to==&ascii8bit);
}
rb_encoding *rb_to_encoding(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(r.tag!=SP_TAG_ENCODING && !sp_rbval_string_bytes(r))
        rb_raise(rb_eTypeError,"wrong argument type %s (expected Encoding)",rb_obj_classname(value));
    return encoding_of(value);
}
VALUE rb_str_encode(VALUE value,VALUE to,int flags,VALUE options) { (void)flags;(void)options;return string_in_encoding(value,encoding_of(to)); }
/* Export keeps the original String on a conversion error. Binary export
 * accepts the bytes as they stand, including non-ASCII text. */
VALUE rb_str_conv_enc(VALUE value,rb_encoding *from,rb_encoding *to) {
    if(!to)return value;
    rb_encoding *current=rb_enc_get(value);
    if(!from)from=current;
    if(from==to)return value;
    if(to!=&ascii8bit && to!=&utf8)rb_raise(rb_eNotImpError,"converting a String to %s is not supported",to->name);
    if(to==&utf8) {
        if(from!=&ascii8bit && from!=&usascii)rb_raise(rb_eNotImpError,"converting a String from %s is not supported",from->name);
        if(!sp_str_ascii_only(RSTRING_PTR(value)))return value;
    }
    if(current==to)return value;
    return rb_enc_associate(rb_str_dup(value),to);
}
VALUE rb_str_export(VALUE value) {
    rb_encoding *to = rb_default_external_encoding();
    const char *bytes = RSTRING_PTR(value);
    rb_encoding *from = sp_str_ascii_name(bytes) ? &usascii : rb_enc_get(value);
    if (from == to) return value;
    if (to != &ascii8bit && to != &utf8 && to != &usascii)
        rb_raise(rb_eNotImpError, "converting a String to %s is not supported", to->name);
    /* Binary export preserves bytes. A failed conversion keeps the input. */
    if (to != &ascii8bit && !sp_str_ascii_only(bytes)) return value;
    VALUE exported = cext_str_new(bytes, RSTRING_LEN(value), to == &ascii8bit);
    if (to == &usascii) sp_String_force_encoding(string(exported), SP_STR_US_ASCII);
    return exported;
}
VALUE rb_str_export_to_enc(VALUE value,rb_encoding *to) { return rb_str_conv_enc(value,NULL,to); }
static sp_String *string(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_STRBUF)return r.v.p;
    rb_raise(rb_eTypeError,"expected a shared String");
}
static VALUE class_path_string(const char *text) {
    VALUE result=rb_utf8_str_new_cstr(text);
    if(sp_bytes_all_ascii7_small(text,strlen(text)))sp_String_force_encoding(string(result),SP_STR_US_ASCII);
    return result;
}
VALUE rb_class_name(VALUE klass) {
    return class_path_string(rb_class2name(klass));
}
VALUE rb_class_path(VALUE klass) {
    sp_RbVal value=sp_cext_rbval(klass);
    if(value.tag==SP_TAG_CLASS && sp_sclass_id_p(value.cls_id)) {
        const char *path=sp_sprintf("#<Class:0x%" PRIxPTR ">",(uintptr_t)value.cls_id);
        SP_GC_ROOT_STR(path);
        return class_path_string(path);
    }
    return rb_class_name(klass);
}
VALUE rb_str_freeze(VALUE v) {
    sp_String_freeze(string(v));return v;
}
VALUE rb_usascii_str_new(const char *bytes,long length) {
    return rb_enc_str_new(bytes,length,&usascii);
}
VALUE rb_usascii_str_new_cstr(const char *bytes) {
    if(!bytes)rb_raise(rb_eArgError,"NULL pointer given");
    return rb_usascii_str_new(bytes,(long)strlen(bytes));
}
VALUE rb_utf8_str_new(const char *bytes,long length) {
    return cext_str_new(bytes,length,0);
}
extern const char *sp_bigint_to_s_base(sp_Bigint *,sp_int);
VALUE rb_big2str(VALUE v,int base) {
    sp_RbVal number=integer(v);
    sp_Bigint *big=number.tag==SP_TAG_BIGINT ? number.v.p : sp_bigint_new_int(number.v.i);
    SP_GC_ROOT(big);
    const char *text=sp_bigint_to_s_base(big,base);
    SP_GC_ROOT_STR(text);
    VALUE str=rb_utf8_str_new_cstr(text);
    sp_String_force_encoding(string(str),SP_STR_US_ASCII);
    return str;
}
static rb_encoding *external_encoding(const char *name) {
    rb_encoding *enc = rb_enc_from_index(rb_enc_find_index(name));
    if (enc != &utf8 && enc != &ascii8bit && enc != &usascii)
        rb_raise(rb_eNotImpError, "unsupported external string encoding: %s", name);
    return enc;
}
VALUE rb_external_str_new_with_enc(const char *s, long len, rb_encoding *enc) {
    if (len < 0) rb_raise(rb_eArgError, "negative string size");
    if (!enc || enc == &ascii8bit) return rb_str_new(s, len);
    if (enc != &utf8 && enc != &usascii) rb_raise(rb_eNotImpError, "unsupported external string encoding");
    /* A failed conversion leaves the bytes in their source encoding. */
    sp_RbVal target = sp_encoding_default_internal();
    rb_encoding *to = target.tag == SP_TAG_NIL ? enc : external_encoding(target.v.s);
    if (s && (enc == &usascii || enc != to)) {
        for (long i = 0; i < len; i++)
            if ((unsigned char)s[i] >= 128) return cext_str_new(s, len, enc == &usascii);
    }
    VALUE result = cext_str_new(s, len, to == &ascii8bit);
    if (to == &usascii) sp_String_force_encoding(string(result), SP_STR_US_ASCII);
    return result;
}
VALUE rb_external_str_new(const char *s, long len) {
    return rb_external_str_new_with_enc(s, len, external_encoding(sp_encoding_default_external().v.s));
}
VALUE rb_locale_str_new(const char *s, long len) {
    return rb_external_str_new_with_enc(s, len, &utf8);
}
VALUE rb_filesystem_str_new(const char *s, long len) { return rb_external_str_new(s, len); }
VALUE rb_external_str_new_cstr(const char *s) { return rb_external_str_new(s, (long)strlen(s)); }
VALUE rb_locale_str_new_cstr(const char *s) { return rb_locale_str_new(s, (long)strlen(s)); }
VALUE rb_filesystem_str_new_cstr(const char *s) { return rb_filesystem_str_new(s, (long)strlen(s)); }
VALUE rb_enc_associate(VALUE value,rb_encoding *encoding) {
    if(encoding!=&ascii8bit && encoding!=&utf8 && encoding!=&usascii)rb_raise(rb_eArgError,"unsupported C extension encoding");
    sp_String_force_encoding(string(value),encoding==&usascii ? SP_STR_US_ASCII : encoding==&ascii8bit);
    return value;
}
VALUE rb_enc_associate_index(VALUE value,int index) {
    rb_encoding *encoding=rb_enc_from_index(index);
    if(!encoding)rb_raise(rb_eArgError,"unknown encoding index %d",index);
    return rb_enc_associate(value,encoding);
}
VALUE rb_utf8_str_new_cstr(const char *bytes) { return rb_utf8_str_new(bytes,(long)strlen(bytes)); }
static sp_String *encoded_string(const char *bytes,long length,rb_encoding *encoding) {
    if(encoding && encoding!=&ascii8bit && encoding!=&utf8 && encoding!=&usascii)
        rb_raise(rb_eArgError,"unsupported C extension encoding");
    sp_String *s=cext_str_alloc(bytes,length,length,!encoding || encoding==&ascii8bit);
    if(encoding==&usascii)sp_String_force_encoding(s,SP_STR_US_ASCII);
    return s;
}
VALUE rb_enc_str_new(const char *bytes,long length,rb_encoding *encoding) {
    return sp_cext_value(sp_box_obj(encoded_string(bytes,length,encoding),SP_BUILTIN_STRBUF));
}
VALUE rb_enc_str_new_cstr(const char *bytes,rb_encoding *encoding) { return rb_enc_str_new(bytes,(long)strlen(bytes),encoding); }
const char *rb_enc_name(rb_encoding *encoding) { return encoding->name; }
int rb_enc_mbminlen(rb_encoding *encoding) { return encoding==&utf16le || encoding==&utf16be ? 2 : 1; }
int rb_enc_mbmaxlen(rb_encoding *encoding) { return encoding==&utf8 || encoding==&utf16le || encoding==&utf16be ? 4 : 1; }
static unsigned int utf8_codepoint(const unsigned char *p,const unsigned char *e,int *length) {
    unsigned int c=p[0];
    int n=c<0x80 ? 1 : (c&0xe0)==0xc0 ? 2 : (c&0xf0)==0xe0 ? 3 : (c&0xf8)==0xf0 ? 4 : 0;
    if(!n || e-p<n)return 0xffffffffu;
    if(n==1) { *length=1;return c; }
    unsigned int cp=c&(0x7fu>>n);
    for(int i=1;i<n;i++) { if((p[i]&0xc0)!=0x80)return 0xffffffffu; cp=(cp<<6)|(p[i]&0x3fu); }
    static const unsigned int least[]={0,0,0x80,0x800,0x10000};
    if(cp<least[n] || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff))return 0xffffffffu;
    *length=n;return cp;
}
unsigned int rb_enc_codepoint_len(const char *p,const char *e,int *length,rb_encoding *encoding) {
    if(e<=p)rb_raise(rb_eArgError,"empty string");
    const unsigned char *u=(const unsigned char *)p;
    unsigned int cp;
    int n=1;
    if(encoding==&utf8)cp=utf8_codepoint(u,(const unsigned char *)e,&n);
    else if(encoding==&ascii8bit)cp=u[0];
    else if(encoding==&usascii)cp=u[0]<0x80 ? u[0] : 0xffffffffu;
    else rb_raise(rb_eArgError,"%s codepoints are not supported",encoding->name);
    if(cp==0xffffffffu)rb_raise(rb_eArgError,"invalid byte sequence in %s",encoding->name);
    if(length)*length=n;
    return cp;
}
VALUE rb_str_to_interned_str(VALUE value) {
    if(rb_type(value)!=T_STRING)rb_raise(rb_eTypeError,"expected a String");
    return sp_cext_value(sp_cext_intern_string(RSTRING_PTR(value)));
}
int rb_enc_mbcput(unsigned int c,void *to,rb_encoding *encoding) {
    if(encoding==&utf8)return c>0x10ffff ? ONIGERR_TOO_BIG_WIDE_CHAR_VALUE : sp_utf8_encode(c,to);
    if(encoding!=&ascii8bit && encoding!=&usascii)
        rb_raise(rb_eNotImpError,"rb_enc_mbcput of %s is not supported",encoding->name);
    if(c>0xff)rb_raise(rb_eRangeError,"%u out of char range",c);
    *(unsigned char *)to=(unsigned char)c;
    return 1;
}
long rb_enc_strlen(const char *p,const char *e,rb_encoding *encoding) {
    if(encoding==&ascii8bit || encoding==&usascii)return e>p ? (long)(e-p) : 0;
    if(encoding!=&utf8)rb_raise(rb_eNotImpError,"rb_enc_strlen of %s is not supported",encoding->name);
    long count=0;
    while(p<e) {
        int n=1;
        utf8_codepoint((const unsigned char *)p,(const unsigned char *)e,&n);
        p+=n;
        count++;
    }
    return count;
}
VALUE rb_str_new_frozen(VALUE value) {
    if(rb_type(value)!=T_STRING)rb_raise(rb_eTypeError,"expected a String");
    sp_RbVal r=sp_cext_rbval(value);
    if(!(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_STRBUF) || sp_String_is_frozen(r.v.p))return value;
    sp_String *src=r.v.p;
    sp_String *copy=encoded_string(src->data,(long)src->len,rb_enc_get(value));
    sp_String_freeze(copy);
    return sp_cext_value(sp_box_obj(copy,SP_BUILTIN_STRBUF));
}
extern const char *sp_str_inspect(const char *);
extern const char *sp_str_dump(const char *);
VALUE rb_str_inspect(VALUE str) {
    const char *text=sp_str_inspect(RSTRING_PTR(str));
    SP_GC_ROOT_STR(text);
    return sp_cext_value(sp_box_str_new(text));
}
VALUE rb_str_dump(VALUE str) {
    const char *text=sp_str_dump(RSTRING_PTR(str));
    SP_GC_ROOT_STR(text);
    return sp_cext_value(sp_box_str_new(text));
}
VALUE rb_enc_interned_str(const char *bytes,long len,rb_encoding *encoding) {
    sp_String *str=encoded_string(bytes,len,encoding);
    sp_String_freeze(str);
    return sp_cext_value(sp_box_obj(str,SP_BUILTIN_STRBUF));
}
VALUE rb_enc_interned_str_cstr(const char *bytes,rb_encoding *encoding) {
    return rb_enc_interned_str(bytes,(long)strlen(bytes),encoding);
}
int sp_cext_enc_coderange(VALUE value) {
    return sp_str_is_ascii7(RSTRING_PTR(value)) ? ENC_CODERANGE_7BIT : ENC_CODERANGE_UNKNOWN;
}
int rb_enc_str_asciicompat_p(VALUE value) {
    rb_encoding *enc=rb_enc_get(value);
    return enc==&utf8 || enc==&ascii8bit || enc==&usascii;
}
int rb_enc_str_asciionly_p(VALUE value) {
    return rb_enc_str_asciicompat_p(value) && rb_enc_str_coderange(value)==ENC_CODERANGE_7BIT;
}
int rb_enc_str_coderange(VALUE value) {
    const char *bytes=RSTRING_PTR(value);
    if(sp_str_ascii_only(bytes))return ENC_CODERANGE_7BIT;
    return sp_str_valid_encoding(bytes) ? ENC_CODERANGE_VALID : ENC_CODERANGE_BROKEN;
}
char *sp_cext_string_cstr(VALUE value) {
    char *bytes=RSTRING_PTR(value);
    if(memchr(bytes,0,(size_t)RSTRING_LEN(value)))rb_raise(rb_eArgError,"string contains null byte");
    return bytes;
}
char *sp_cext_string_ptr(VALUE v) {
    sp_RbVal r=sp_cext_rbval(v);
    if(sp_rbval_is_string(r))return (char *)sp_rbval_string_bytes(r);
    return string(v)->data;
}
long sp_cext_string_len(VALUE v) {
    sp_RbVal r=sp_cext_rbval(v);
    if(sp_rbval_is_string(r))return (long)sp_str_byte_len(sp_rbval_string_bytes(r));
    return (long)string(v)->len;
}
/* The String keeps its encoding whatever the bytes, which are C's memory and have no header to ask */
VALUE rb_str_cat(VALUE v,const char *s,long len) {
    if(len<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    sp_String *to=string(v);
    if(sp_String_is_immutable(to))sp_raise_frozen_str(to->data);
    if(!len || !s) { sp_fd_sync_binary(to);return v; }
    const int ascii=(to->len==0 || sp_fd_is_ascii7(to)) && len<=64 && sp_bytes_all_ascii7_small(s,(size_t)len);
    if(len>INT64_MAX/2-64-to->len)rb_raise(rb_eArgError,"string size too big");
    int64_t end=to->len+len;
    sp_fd_append_len(to,s,len);
    if(to->len!=end)rb_raise(rb_eNoMemError,"string allocation failed");
    if(ascii)sp_fd_mark_ascii7(to);
    return v;
}
VALUE rb_enc_str_buf_cat(VALUE value,const char *bytes,long len,rb_encoding *encoding) {
    if(!encoding)return rb_str_cat(value,bytes,len);
    VALUE suffix=rb_enc_str_new(bytes,len,encoding);
    rb_encoding *own=rb_enc_get(value);
    /* (ASCII text fits each encoding: a long String is not read for it) */
    rb_encoding *result=sp_str_ascii_only(RSTRING_PTR(suffix)) ? own : rb_enc_check(value,suffix);
    rb_str_cat(value,RSTRING_PTR(suffix),RSTRING_LEN(suffix));
    return result==own ? value : rb_enc_associate(value,result);
}
VALUE rb_str_cat_cstr(VALUE v,const char *s) { return rb_str_cat(v,s,(long)strlen(s)); }
extern sp_RbVal sp_poly_str_shl_builtin(sp_RbVal,sp_RbVal);
VALUE rb_str_concat(VALUE v,VALUE other) {
    (void)string(v);
    sp_poly_str_shl_builtin(sp_cext_rbval(v),sp_cext_rbval(other));
    return v;
}
static sp_String *writable_string(VALUE v) {
    sp_String *s=string(v);
    if(sp_String_is_immutable(s))sp_raise_frozen_str(s->data);
    return s;
}
static void string_room(sp_String *s,long len) {
    if(len>INT64_MAX/2-64)rb_raise(rb_eArgError,"string size too big");
    if(!sp_fd_grow(s,len))rb_raise(rb_eNoMemError,"string allocation failed");
}
/* the bytes past the old length are zero, where CRuby leaves them unset */
VALUE rb_str_resize(VALUE v,long len) {
    if(len<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    sp_String *s=writable_string(v);
    if(len>s->len) { string_room(s,len);memset(s->data+s->len,0,(size_t)(len-s->len)); }
    s->len=len;s->data[len]=0;
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
    return v;
}
VALUE rb_str_times(VALUE str,VALUE count) {
    long n=NUM2LONG(count);
    const char *text=sp_str_repeat(RSTRING_PTR(str),n);
    SP_GC_ROOT_STR(text);
    return sp_cext_value(sp_box_str_new(text));
}
extern sp_PolyArray *sp_StrArray_to_poly_handles(sp_StrArray *);
VALUE rb_str_split(VALUE str,const char *sep) {
    VALUE delim=rb_str_new_cstr(sep);
    const char *text=RSTRING_PTR(str);
    if(!sp_str_is_binary(text)&&!sp_str_ascii_only(text)&&!sp_str_ascii_only(RSTRING_PTR(delim))) {
        sp_str_check_valid(text);
        sp_str_enc_incompatible(0);
    }
    sp_StrArray *parts=sp_str_split_drop_trailing(RSTRING_PTR(str),RSTRING_PTR(delim));
    return sp_cext_value(sp_box_poly_array(sp_StrArray_to_poly_handles(parts)));
}
VALUE rb_str_locktmp(VALUE v) {
    sp_String *s=string(v);
    if(sp_String_is_frozen(s))sp_raise_frozen_str(s->data);
    if(s->temporarily_locked)rb_raise(rb_eRuntimeError,"temporal locking already locked string");
    s->temporarily_locked=1;
    return v;
}
VALUE rb_str_unlocktmp(VALUE v) {
    sp_String *s=string(v);
    if(sp_String_is_frozen(s))sp_raise_frozen_str(s->data);
    if(!s->temporarily_locked)rb_raise(rb_eRuntimeError,"temporal unlocking already unlocked string");
    s->temporarily_locked=0;
    return v;
}
void rb_str_modify(VALUE v) {
    sp_String *s=writable_string(v);
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
}
void rb_str_modify_expand(VALUE v,long expand) {
    if(expand<0)rb_raise(rb_eArgError,"negative expanding string size");
    sp_String *s=writable_string(v);
    if(expand>INT64_MAX/2-64-s->len)rb_raise(rb_eArgError,"string size too big");
    string_room(s,s->len+expand);
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
}
void rb_str_set_len(VALUE v,long len) {
    sp_String *s=writable_string(v);
    if(len<0||len>s->cap)rb_raise(rb_eArgError,"probable buffer overflow: %ld for %ld",len,(long)s->cap);
    s->len=len;s->data[len]=0;
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
}
extern sp_RbVal sp_poly_str_shl_builtin(sp_RbVal,sp_RbVal);
VALUE rb_str_append(VALUE v,VALUE s) {
    (void)string(v);
    StringValue(s);
    sp_poly_str_shl_builtin(sp_cext_rbval(v),sp_cext_rbval(s));
    return v;
}
VALUE rb_str_buf_append(VALUE v,VALUE s) { return rb_str_append(v,s); }
VALUE rb_str_buf_new(long capacity) {
    if(capacity<0)rb_raise(rb_eArgError,"negative string size (or size too big)");
    return sp_cext_value(sp_box_obj(cext_str_alloc(NULL,0,capacity,1),SP_BUILTIN_STRBUF));
}
extern sp_int sp_str_length(const char *);
extern size_t sp_utf8_byte_offset(const char *,sp_int);
/* a new shared String of these bytes in the encoding of `like` */
static VALUE string_like(const char *bytes,long len,const char *like) {
    int mode=sp_str_encoding_mode_of(like);
    sp_String *copy=cext_str_alloc(bytes,len,len,mode==SP_STR_BINARY);
    if(mode==SP_STR_US_ASCII)sp_String_force_encoding(copy,mode);
    return sp_cext_value(sp_box_obj(copy,SP_BUILTIN_STRBUF));
}
static const char *scrub_replacement(VALUE repl) {
    StringValue(repl);
    const char *bytes = RSTRING_PTR(repl);
    if (sp_str_is_binary(bytes) && !sp_str_ascii_only(bytes)) sp_str_enc_incompatible(0);
    return bytes;
}
VALUE rb_str_scrub(VALUE v, VALUE repl) {
    int block = rb_block_given_p();
    if (block && !NIL_P(repl)) rb_raise(rb_eArgError, "both of block and replacement given");
    const char *s = RSTRING_PTR(v);
    if (sp_str_is_binary(s) || sp_str_valid_encoding(s)) return Qnil;
    if (!block) {
        const char *r = NIL_P(repl) ? NULL : scrub_replacement(repl);
        /* to_str may have changed v: its bytes are still read as UTF-8 */
        long size = RSTRING_LEN(v);
        sp_int bad;
        s = RSTRING_PTR(v);
        if (sp_str_scrub_bad(s, size, 0, &bad) == size) return Qnil;
        if (sp_str_is_binary(s)) s = RSTRING_PTR(rb_utf8_str_new(s, size));
        const char *result = sp_str_scrub(s, r);
        SP_GC_ROOT_STR(result);
        return rb_utf8_str_new(result, (long)sp_str_byte_len(result));
    }
    long len = RSTRING_LEN(v);
    VALUE out = rb_utf8_str_new("", 0);
    for (sp_int pos = 0; pos < len;) {
        sp_int n, at = sp_str_scrub_bad(s, len, pos, &n);
        /* s + pos has no marker byte before it to give an encoding */
        if (at > pos) sp_fd_append_encoded(string(out), s + pos, at - pos, -1);
        if (at == len) break;
        sp_cext_arena_mark mark = sp_cext_arena_enter();
        VALUE bad = rb_utf8_str_new(s + at, n);
        const char *r = sp_str_scrub_repl(scrub_replacement(rb_yield(bad)));
        if (RSTRING_PTR(v) != s || RSTRING_LEN(v) != len) rb_raise(rb_eRuntimeError, "string modified");
        rb_str_cat(out, r, (long)sp_str_byte_len(r));
        sp_cext_arena_restore(mark);
        pos = at + n;
    }
    return out;
}
VALUE rb_str_substr(VALUE v,long beg,long len) {
    const char *bytes=RSTRING_PTR(v);
    const char *part=sp_str_sub_range(bytes,beg,len);
    if(!part)return Qnil;
    return string_like(part,(long)sp_str_byte_len(part),bytes);
}
long rb_str_strlen(VALUE v) { return (long)sp_str_length(RSTRING_PTR(v)); }
VALUE rb_str_length(VALUE v) { return LONG2NUM(rb_str_strlen(v)); }
long rb_str_offset(VALUE v,long pos) { return (long)sp_utf8_byte_offset(RSTRING_PTR(v),pos); }
/* Spinel's locale is UTF-8. Binary bytes outside ASCII cannot convert,
 * so export returns the input unchanged as CRuby does. */
VALUE rb_str_export_locale(VALUE v) {
    if(rb_enc_get(v)==&utf8)return v;
    const char *bytes=RSTRING_PTR(v);long len=RSTRING_LEN(v);
    for(long i=0;i<len;i++)if((unsigned char)bytes[i]>=0x80)return v;
    return cext_str_new(bytes,len,0);
}
VALUE rb_str_encode_ospath(VALUE path) { return path; }
VALUE rb_str_dup(VALUE v) {
    const char *bytes=RSTRING_PTR(v);
    return string_like(bytes,RSTRING_LEN(v),bytes);
}
VALUE rb_str_new_shared(VALUE v) { return rb_str_dup(v); }
VALUE rb_str_new_static(const char *s,long n) { return rb_str_new(s,n); }
VALUE rb_str_subseq(VALUE v,long beg,long len) {
    long size=RSTRING_LEN(v);
    if(beg<0 || beg>size || len<0 || len>size-beg)return Qnil;
    const char *bytes=RSTRING_PTR(v);
    return string_like(bytes+beg,len,bytes);
}
VALUE rb_sym_to_s(VALUE symbol) { return rb_str_dup(rb_sym2str(symbol)); }
VALUE rb_str_replace(VALUE v,VALUE from) {
    sp_String *s=writable_string(v);
    const char *bytes=RSTRING_PTR(from);
    long len=RSTRING_LEN(from);
    if(bytes==s->data)return v;
    int mode=sp_str_encoding_mode_of(bytes);
    if(len>s->len)string_room(s,len);
    memcpy(s->data,bytes,(size_t)len);
    s->len=len;s->data[len]=0;
    cext_mark_str_ext_writable(s);
    sp_fd_publish(s);
    sp_String_force_encoding(s,mode);
    return v;
}
void rb_io_set_nonblock(rb_io_t *io) {
    extern int sp_io_fd_set_nonblock(int fd);
    int error = sp_io_fd_set_nonblock(io->fd);
    if (error) { errno = error; rb_sys_fail(NULL); }
}

static sp_PolyArray *array(VALUE value) {
    sp_RbVal r=sp_cext_rbval(value);
    if(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_POLY_ARRAY)return r.v.p;
    rb_raise(rb_eTypeError,"expected a widened Array");
}
extern sp_bool sp_PolyArray_include(sp_PolyArray *,sp_RbVal);
VALUE rb_ary_includes(VALUE ary,VALUE item) {
    return sp_PolyArray_include(array(ary),sp_cext_rbval(item)) ? Qtrue : Qfalse;
}
VALUE rb_ary_new(void) { return sp_cext_value(sp_box_poly_array(sp_PolyArray_new())); }
extern sp_RbVal sp_range_new_box(sp_RbVal,sp_RbVal,sp_int);
VALUE rb_range_new(VALUE first,VALUE last,int excl) {
    return sp_cext_value(sp_range_new_box(sp_cext_rbval(first),sp_cext_rbval(last),excl!=0));
}
int rb_range_values(VALUE range,VALUE *first,VALUE *last,int *excl) {
    sp_RbVal r=sp_cext_rbval(range);
    if(sp_cext_range_values(r,first,last,excl))return 1;
    if(r.tag==SP_TAG_OBJ && r.cls_id==SP_BUILTIN_ENUMERATOR && ((sp_Enumerator *)r.v.p)->is_aseq)return 0;
    if(!rb_respond_to(range,rb_intern("begin")) || !rb_respond_to(range,rb_intern("end")) ||
       !rb_respond_to(range,rb_intern("exclude_end?")))return 0;
    *first=rb_funcall(range,rb_intern("begin"),0);
    *last=rb_funcall(range,rb_intern("end"),0);
    *excl=RTEST(rb_funcall(range,rb_intern("exclude_end?"),0));
    return 1;
}
/* Does obj say it has to_int? The arity of its respond_to? says how many
 * arguments to hand it, so an ArgumentError from inside goes on. A
 * BasicObject has no `method` to ask: a hook that takes one argument says so
 * when handed two. */
static VALUE ask_to_int(VALUE obj) {
    return rb_funcall(obj, rb_intern("respond_to?"), 2, ID2SYM(rb_intern("to_int")), Qtrue);
}
static VALUE ask_to_int_again(VALUE obj, VALUE error) {
    VALUE said = rb_funcall(error, rb_intern("message"), 0);
    if (!strstr(StringValueCStr(said), "(given 2, expected 1)")) rb_exc_raise(error);
    return rb_funcall(obj, rb_intern("respond_to?"), 1, ID2SYM(rb_intern("to_int")));
}
static VALUE hook_arity(VALUE obj) {
    VALUE hook = rb_funcall(obj, rb_intern("method"), 1, ID2SYM(rb_intern("respond_to?")));
    return rb_funcall(hook, rb_intern("arity"), 0);
}
static VALUE no_arity(VALUE obj, VALUE error) { (void)obj; (void)error; return Qnil; }
static int method_in_class(VALUE obj, const char *name) {
    VALUE klass = rb_obj_class(obj), sym = ID2SYM(rb_intern(name));
    return RTEST(rb_funcall(klass, rb_intern("method_defined?"), 1, sym)) ||
           RTEST(rb_funcall(klass, rb_intern("private_method_defined?"), 1, sym));
}
static int has_to_int(VALUE obj) {
    if (rb_obj_is_kind_of(obj, rb_cObject) != Qtrue) {
        if (!method_in_class(obj, "respond_to?")) return method_in_class(obj, "to_int");
        return RTEST(rb_rescue2(ask_to_int, obj, ask_to_int_again, obj, rb_eArgError, (VALUE)0));
    }
    /* (a `method` of the program's own fails the lookup: ask with two) */
    if (rb_rescue2(hook_arity, obj, no_arity, obj, rb_eStandardError, (VALUE)0) == INT2FIX(1))
        return RTEST(rb_funcall(obj, rb_intern("respond_to?"), 1, ID2SYM(rb_intern("to_int"))));
    return RTEST(ask_to_int(obj));
}
VALUE rb_hash(VALUE obj) {
    VALUE code = rb_funcall(obj, rb_intern("hash"), 0);
    if (!FIXNUM_P(code) && rb_type(code) != T_BIGNUM) {
        const char *name = NIL_P(code) ? "nil" : code == Qtrue ? "true" : code == Qfalse ? "false" : rb_obj_classname(code);
        if (!has_to_int(code))   /* a private one too */
            rb_raise(rb_eTypeError, "no implicit conversion of %s into Integer", name);
        code = rb_funcall(code, rb_intern("to_int"), 0);
        if (!FIXNUM_P(code) && rb_type(code) != T_BIGNUM)
            rb_raise(rb_eTypeError, "can't convert %s to Integer (%s#to_int gives %s)", name, name, rb_obj_classname(code));
    }
    if (FIXNUM_P(code) && code != INT2FIX(0)) return code;
    /* CRuby keeps the low magnitude bits and sets the Fixnum sign bit
       for a negative Bignum or a zero low part. */
    uintptr_t word;
    int sign = FIXNUM_P(code) ? (word = 0, 0) : rb_integer_pack(code, &word, 1, sizeof word, 0, INTEGER_PACK_NATIVE_BYTE_ORDER | INTEGER_PACK_2COMP);
    intptr_t low = (sign < 0 ? -word : word) & RUBY_FIXNUM_MAX;
    return LONG2FIX(sign < 0 || !low ? RUBY_FIXNUM_MIN + low : low);
}
VALUE rb_hash_new(void) { return sp_cext_value(sp_cext_hash_new()); }
VALUE rb_hash_new_capa(long capacity) {
    if(capacity<0)rb_raise(rb_eArgError,"negative hash size");
    return rb_hash_new();
}
VALUE rb_hash_aset(VALUE hash,VALUE key,VALUE value) {
    sp_cext_hash_set(sp_cext_rbval(hash),sp_cext_rbval(key),sp_cext_rbval(value));
    return value;
}
void rb_hash_bulk_insert(long n,const VALUE *items,VALUE hash) {
    if(n<0 || n%2)rb_raise(rb_eArgError,"expected key-value pairs");
    for(long i=0;i<n;i+=2)rb_hash_aset(hash,items[i],items[i+1]);
}
size_t sp_cext_hash_size(VALUE hash) { return (size_t)sp_cext_hash_len(sp_cext_rbval(hash)); }
size_t rb_hash_size_num(VALUE hash) { return sp_cext_hash_size(hash); }
VALUE rb_hash_size(VALUE hash) { return SIZET2NUM(rb_hash_size_num(hash)); }
VALUE rb_hash_lookup2(VALUE hash,VALUE key,VALUE fallback) {
    sp_RbVal value;
    return sp_cext_hash_find(sp_cext_rbval(hash),sp_cext_rbval(key),&value) ? sp_cext_value(value) : fallback;
}
VALUE rb_hash_fetch(VALUE hash,VALUE key) {
    return sp_cext_value(sp_cext_hash_fetch(sp_cext_rbval(hash),sp_cext_rbval(key)));
}
VALUE rb_hash_delete(VALUE hash,VALUE key) {
    return sp_cext_value(sp_cext_hash_delete(sp_cext_rbval(hash),sp_cext_rbval(key)));
}
VALUE rb_hash_lookup(VALUE hash,VALUE key) { return rb_hash_lookup2(hash,key,Qnil); }
VALUE rb_hash_dup(VALUE hash) {
    return sp_cext_value(sp_cext_hash_copy(sp_cext_rbval(hash)));
}
VALUE rb_hash_set_ifnone(VALUE hash,VALUE value) {
    sp_cext_hash_set_default(sp_cext_rbval(hash),sp_cext_rbval(value));
    return hash;
}
void sp_poly_hash_pair(sp_RbVal, sp_int, sp_RbVal *, sp_RbVal *);
VALUE rb_extract_keywords(VALUE *hash) {
    sp_RbVal source = sp_cext_rbval(*hash);
    sp_int len = sp_cext_hash_len(source);
    VALUE keywords = len ? Qfalse : *hash;
    VALUE rest = Qfalse;
    sp_RbVal key = sp_box_nil(), value = sp_box_nil();
    SP_GC_ROOT_RBVAL(key);
    SP_GC_ROOT_RBVAL(value);
    for (sp_int i = 0; i < len; i++) {
        sp_poly_hash_pair(source, i, &key, &value);
        VALUE k = sp_cext_value(key);
        VALUE *part = SYMBOL_P(k) ? &keywords : &rest;
        if (!*part) *part = rb_hash_new();
        rb_hash_aset(*part, k, sp_cext_value(value));
    }
    *hash = rest;
    return keywords;
}
VALUE rb_hash_clear(VALUE hash) { sp_cext_hash_empty(sp_cext_rbval(hash)); return hash; }
VALUE rb_hash_freeze(VALUE hash) { return rb_obj_freeze(hash); }
void rb_hash_foreach(VALUE hash,int (*each)(VALUE,VALUE,VALUE),VALUE arg) {
    (void)sp_cext_hash_len(sp_cext_rbval(hash));
    int SP_CLEANUP(sp_hash_iter_leave) mark=sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER,sp_cext_rbval(hash).v.p,NULL);
    sp_RbVal key,value;
    while(sp_cext_hash_step(sp_cext_rbval(hash),mark,&key,&value)) {
        VALUE k=sp_cext_value(key);
        VALUE v=sp_cext_value(value);
        int answer=each(k,v,arg);
        if(answer==ST_STOP)break;
        if(answer==ST_DELETE)sp_hash_transform_remove(sp_cext_rbval(hash),sp_cext_rbval(k));
        else if(answer!=ST_CONTINUE && answer!=ST_CHECK)rb_raise(rb_eNotImpError,"rb_hash_foreach: ST_REPLACE is not supported");
    }
}
typedef struct { VALUE target; rb_hash_update_func *merge; } HashUpdate;
static int update_entry(VALUE key,VALUE incoming,VALUE arg) {
    HashUpdate *update=(HashUpdate *)(uintptr_t)arg;
    if(update->merge) {
        VALUE old=rb_hash_lookup2(update->target,key,Qundef);
        if(old!=Qundef)incoming=update->merge(key,old,incoming);
    }
    rb_hash_aset(update->target,key,incoming);
    return ST_CONTINUE;
}
VALUE rb_hash_update_by(VALUE target,VALUE source,rb_hash_update_func *merge) {
    sp_cext_hash_check_write(sp_cext_rbval(target));
    HashUpdate update={target,merge};
    rb_hash_foreach(source,update_entry,(VALUE)(uintptr_t)&update);
    return target;
}
VALUE rb_ary_new_capa(long capacity) {
    if(capacity<0)rb_raise(rb_eArgError,"negative array size");
    /* Capacity is a reservation hint; clamp huge hints safely while honoring normal pre-sizing. */
    if(capacity>(1L<<20))capacity=(1L<<20);
    return sp_cext_value(sp_box_poly_array(capacity>0?sp_PolyArray_new_cap((sp_int)capacity):sp_PolyArray_new()));
}
VALUE rb_ary_push(VALUE v,VALUE item) { sp_cext_ary_push(sp_cext_rbval(v),sp_cext_rbval(item));return v; }
VALUE rb_ary_cat(VALUE ary,const VALUE *items,long n) {
    if(n<0)rb_raise(rb_eArgError,"negative array size");
    sp_PolyArray *a=array(ary);
    if(a->frozen)sp_raise_frozen_array_at(a,SP_BUILTIN_POLY_ARRAY);
    for(long i=0;i<n;i++)sp_PolyArray_push(a,sp_cext_rbval(items[i]));
    return ary;
}
VALUE rb_ary_new_from_values(long n,const VALUE *values) {
    if(n<0)rb_raise(rb_eArgError,"negative array size");
    if((uintmax_t)n>SIZE_MAX/sizeof(sp_RbVal))rb_raise(rb_eArgError,"array size too big");
    sp_PolyArray *a=n?sp_PolyArray_new_cap((sp_int)n):sp_PolyArray_new();
    for(long i=0;i<n;i++)a->data[i]=sp_cext_rbval(values[i]);
    a->len=(sp_int)n;
    return sp_cext_value(sp_box_poly_array(a));
}
VALUE rb_ary_new_from_args(long n,...) {
    if(n<0)rb_raise(rb_eArgError,"negative array size");
    if((uintmax_t)n>SIZE_MAX/sizeof(sp_RbVal))rb_raise(rb_eArgError,"array size too big");
    sp_PolyArray *a=n?sp_PolyArray_new_cap((sp_int)n):sp_PolyArray_new();
    va_list ap;va_start(ap,n);
    for(long i=0;i<n;i++)a->data[i]=sp_cext_rbval(va_arg(ap,VALUE));
    va_end(ap);
    a->len=(sp_int)n;
    return sp_cext_value(sp_box_poly_array(a));
}
VALUE rb_ary_pop(VALUE v) {
    return sp_cext_value(sp_cext_ary_pop(sp_cext_rbval(v)));
}
VALUE rb_ary_shift(VALUE ary) {
    return sp_cext_value(sp_cext_ary_shift(array(ary)));
}
VALUE rb_ary_unshift(VALUE ary,VALUE item) {
    sp_PolyArray_insert(array(ary),0,sp_cext_rbval(item));
    return ary;
}
VALUE rb_ary_clear(VALUE ary) {
    sp_PolyArray *a=array(ary);
    if(a->frozen)sp_raise_frozen_array_at(a,SP_BUILTIN_POLY_ARRAY);
    a->len=0;
    return ary;
}
VALUE rb_ary_reverse(VALUE v) {
    sp_cext_ary_reverse(sp_cext_rbval(v));
    return v;
}
VALUE rb_ary_sort(VALUE v) {
    return sp_cext_value(sp_cext_ary_sort(sp_cext_rbval(v),rb_block_given_p(),0));
}
VALUE rb_ary_sort_bang(VALUE v) {
    sp_cext_ary_sort(sp_cext_rbval(v),rb_block_given_p(),1);
    return v;
}
void rb_ary_store(VALUE v,long index,VALUE item) {
    sp_cext_ary_store(sp_cext_rbval(v),index,sp_cext_rbval(item));
}
VALUE rb_ary_resize(VALUE ary,long size) {
    sp_PolyArray *a=array(ary);
    if(size<0)rb_raise(rb_eArgError,"negative array size");
    if((uintmax_t)size>SIZE_MAX/sizeof(sp_RbVal))rb_raise(rb_eArgError,"array size too big");
    if(a->frozen)sp_raise_frozen_array_at(a,SP_BUILTIN_POLY_ARRAY);
    if(size>a->len)rb_ary_store(ary,size-1,Qnil);
    else a->len=(sp_int)size;
    return ary;
}
VALUE rb_ary_delete_at(VALUE ary,long index) {
    return sp_cext_value(sp_PolyArray_delete_at(array(ary),(sp_int)index));
}
/* A new Array of the elements from begin, as CRuby's rb_ary_subseq: nil when
 * begin is past the end or either bound is negative. */
VALUE rb_ary_subseq(VALUE v,long begin,long length) {
    long len=sp_cext_array_len(v);
    if(begin>len || begin<0 || length<0)return Qnil;
    if(length>len-begin)length=len-begin;
    sp_PolyArray *slice=length?sp_PolyArray_new_cap((sp_int)length):sp_PolyArray_new();
    SP_GC_ROOT(slice);
    sp_RbVal ary=sp_cext_rbval(v);
    if(ary.cls_id==SP_BUILTIN_POLY_ARRAY) {
        sp_PolyArray *a=ary.v.p;
        if(length)memcpy(slice->data,a->data+begin,(size_t)length*sizeof(sp_RbVal));
    } else {
        for(long i=0;i<length;i++)sp_PolyArray_push(slice,sp_cext_ary_get(ary,begin+i));
    }
    slice->len=(sp_int)length;
    return sp_cext_value(sp_box_poly_array(slice));
}
VALUE rb_ary_dup(VALUE ary) { return rb_ary_subseq(ary,0,RARRAY_LEN(ary)); }
VALUE rb_ary_freeze(VALUE ary) { return rb_obj_freeze(ary); }
VALUE rb_assoc_new(VALUE key,VALUE value) { return rb_ary_new_from_args(2,key,value); }
extern sp_PolyArray *sp_poly_set_operand(sp_RbVal);
extern sp_PolyArray *sp_PolyArray_concat(sp_PolyArray *,sp_PolyArray *);
extern sp_PolyArray *sp_PolyArray_append_all(sp_PolyArray *,sp_PolyArray *);
extern sp_PolyArray *sp_PolyArray_replace_from(sp_PolyArray *,sp_RbVal);
VALUE rb_ary_plus(VALUE a,VALUE b) {
    sp_PolyArray *other=sp_poly_set_operand(sp_cext_rbval(b));
    return sp_cext_value(sp_box_poly_array(sp_PolyArray_concat(array(a),other)));
}
VALUE rb_ary_concat(VALUE a,VALUE b) {
    sp_PolyArray *other=sp_poly_set_operand(sp_cext_rbval(b));
    SP_GC_ROOT(other);
    if(other->len)sp_PolyArray_append_all(array(a),other);
    return a;
}
VALUE rb_ary_replace(VALUE a,VALUE b) {
    sp_PolyArray_replace_from(array(a),sp_cext_rbval(b));
    return a;
}
void sp_hash_transform_remove(sp_RbVal, sp_RbVal);
static void keyword_error(const char *kind,VALUE keys) {
    VALUE names=rb_str_new_cstr("");
    long n=RARRAY_LEN(keys);
    for(long i=0;i<n;i++) {
        VALUE name=rb_sprintf("%+"PRIsVALUE,rb_ary_entry(keys,i));
        if(i)rb_str_cat_cstr(names,", ");
        rb_str_cat(names,RSTRING_PTR(name),RSTRING_LEN(name));
    }
    rb_raise(rb_eArgError,"%s keyword%s: %"PRIsVALUE,kind,n>1 ? "s" : "",names);
}
static int keyword_key(VALUE key,VALUE value,VALUE keys) {
    (void)value;
    rb_ary_push(keys,key);
    return ST_CONTINUE;
}
int rb_get_kwargs(VALUE hash,const ID *ids,int required,int optional,VALUE *values) {
    int rest=optional<0,found=0;
    if(rest)optional=-1-optional;
    if(required<0 || required>INT_MAX-optional)rb_raise(rb_eArgError,"invalid keyword count");
    int total=required+optional;
    VALUE missing=Qnil;
    for(int i=0;i<total;i++) {
        if(i==required && !NIL_P(missing))break;
        VALUE key=ID2SYM(ids[i]);
        VALUE v=NIL_P(hash) ? Qundef : rb_hash_lookup2(hash,key,Qundef);
        if(values)values[i]=v;
        if(v!=Qundef) {
            found++;
            if(values)sp_hash_transform_remove(sp_cext_rbval(hash),sp_cext_rbval(key));
        } else if(i<required) {
            if(NIL_P(missing))missing=rb_ary_new();
            rb_ary_push(missing,key);
        }
    }
    if(!NIL_P(missing))keyword_error("missing",missing);
    if(!rest && !NIL_P(hash) && RHASH_SIZE(hash)>(size_t)(values ? 0 : found)) {
        /* A count-only call removes known keys only to report the unknown ones. */
        if(!values) {
            for(int i=0;i<total;i++)
                sp_hash_transform_remove(sp_cext_rbval(hash),sp_cext_rbval(ID2SYM(ids[i])));
        }
        VALUE unknown=rb_ary_new();
        rb_hash_foreach(hash,keyword_key,unknown);
        keyword_error("unknown",unknown);
    }
    return found;
}
VALUE rb_hash_aref(VALUE hash,VALUE key) {
    sp_RbVal h=sp_cext_rbval(hash), k=sp_cext_rbval(key);
    if(sp_cext_hash_has_default_proc(h))
        return sp_cext_value(call_ruby_unlocked(CEXT_HASH_GET, NULL, h, 1, &k, NULL, NULL));
    return sp_cext_value(sp_cext_hash_get(h,k));
}
extern sp_RbVal sp_poly_index_poly_cold(sp_RbVal,sp_RbVal);
extern sp_RbVal sp_poly_slice_or_call(sp_RbVal,sp_RbVal,sp_RbVal);
VALUE rb_ary_aref(int argc,const VALUE *argv,VALUE v) {
    if(argc<1 || argc>2)rb_error_arity(argc,1,2);
    (void)array(v);
    sp_RbVal receiver=sp_cext_rbval(v), index=sp_cext_rbval(argv[0]);
    if(argc==1)return sp_cext_value(sp_poly_index_poly_cold(receiver,index));
    return sp_cext_value(sp_poly_slice_or_call(receiver,index,sp_cext_rbval(argv[1])));
}
VALUE rb_ary_entry(VALUE v,long i) { return sp_cext_value(sp_cext_ary_get(sp_cext_rbval(v),i)); }
long sp_cext_array_len(VALUE v) { return (long)sp_cext_ary_len(sp_cext_rbval(v)); }
const VALUE *rb_array_const_ptr(VALUE v) {
    long n=RARRAY_LEN(v);
    VALUE handle;
    VALUE *items=sp_cext_allocv(&handle,sizeof(*items),(size_t)n);
    for(long i=0;i<n;i++)items[i]=rb_ary_entry(v,i);
    return items;
}
ID rb_intern(const char *name) {
    if(!sp_json_sym_intern_fn)sp_raise_cls("RuntimeError","C extension symbol hook is missing");
    return (ID)sp_json_sym_intern_fn(name);
}
const char *rb_id2name(ID id) {
    const char *name = sp_sym_name_fn ? sp_sym_name_fn((sp_sym)id) : NULL;
    return name == sp_str_empty ? NULL : name;
}
static const char *required_id_name(ID id) {
    const char *name = rb_id2name(id);
    if (!name) rb_raise(rb_eArgError, "unknown ID");
    return name;
}

void rb_fd_fix_cloexec(int fd) {
    int flags=fcntl(fd,F_GETFD);
    if(flags<0)rb_bug("rb_fd_fix_cloexec: F_GETFD failed for %d: %s",fd,strerror(errno));
    int want=fd<=2 ? flags & ~FD_CLOEXEC : flags | FD_CLOEXEC;
    if(want!=flags && fcntl(fd,F_SETFD,want)<0)
        rb_bug("rb_fd_fix_cloexec: F_SETFD failed for %d: %s",fd,strerror(errno));
}
int rb_cloexec_open(const char *path,int flags,mode_t mode) {
    int fd=open(path,flags|O_CLOEXEC,mode);
    if(fd>=0 && fd<=2)rb_fd_fix_cloexec(fd);
    return fd;
}
int rb_cloexec_fcntl_dupfd(int fd,int minfd) { return fcntl(fd,F_DUPFD_CLOEXEC,minfd); }
int rb_cloexec_dup(int fd) { return rb_cloexec_fcntl_dupfd(fd,3); }
enum { ID_OTHER, ID_CONST, ID_GLOBAL, ID_INSTANCE, ID_CLASS, ID_LOCAL, ID_ATTRSET };

static int id_kind(ID id) {
    const char *name=rb_id2name(id);
    if(!name || !*name || strlen(name)!=sp_str_byte_len(name))return ID_OTHER;
    if(!strcmp(name,"[]="))return ID_ATTRSET;
    const char *p=name;
    const int bang=*p=='!';
    int kind=ID_LOCAL;
    if(*p=='$') {
        kind=ID_GLOBAL;
        p++;
        if(*p && strchr("~*$?!@/\\;,.=:<>\"&`'+0",*p))p++;
        else if(*p>='1' && *p<='9')p+=strspn(p,"0123456789");
        else if(*p=='-' && sp_ident_continue((unsigned char)p[1])) {
            uint32_t cp;
            p++;
            p+=sp_utf8_decode(p,&cp);
        } else {
            if(!sp_ident_continue((unsigned char)*p))return ID_OTHER;
            while(sp_ident_continue((unsigned char)*p))p++;
        }
    } else {
        if(bang)p++;   /* CRuby reads "!foo=" as a writer's name */
        if(*p=='@' && !bang) {
            kind=p[1]=='@' ? ID_CLASS : ID_INSTANCE;
            p+=kind==ID_CLASS ? 2 : 1;
        }
        if(!sp_ident_continue((unsigned char)*p) || (*p>='0' && *p<='9'))return ID_OTHER;
        while(sp_ident_continue((unsigned char)*p))p++;
        if(kind==ID_LOCAL) {
            if((*p=='?' || *p=='!') && p[1]=='=')p++;
            if(sp_const_initial_p(name))kind=ID_CONST;
        }
    }
    if(*p=='=' && !p[1])return ID_ATTRSET;
    return *p || bang ? ID_OTHER : kind;
}
int rb_is_const_id(ID id) { return id_kind(id)==ID_CONST; }
int rb_is_global_id(ID id) { return id_kind(id)==ID_GLOBAL; }
int rb_is_instance_id(ID id) { return id_kind(id)==ID_INSTANCE; }
int rb_is_class_id(ID id) { return id_kind(id)==ID_CLASS; }
int rb_is_local_id(ID id) { return id_kind(id)==ID_LOCAL; }
int rb_is_attrset_id(ID id) { return id_kind(id)==ID_ATTRSET; }
/* GC.start: with threads the others are stopped first, their roots published */
void rb_gc_start(void) { sp_gc_collect_request(); }
ID rb_frame_this_func(void) { return sp_cext_current_frame.method; }
int rb_block_given_p(void) { return current_block!=NULL; }
VALUE rb_block_proc(void) {
    if(!current_block)rb_raise(rb_eArgError,"tried to create Proc object without a block");
    return sp_cext_value(sp_box_obj(current_block,SP_BUILTIN_PROC));
}
void rb_need_block(void) {
    if(!current_block)sp_raise_cls("LocalJumpError","no block given");
}
VALUE rb_yield_values2(int argc,const VALUE *argv) {
    rb_need_block();
    if(argc<0 || argc>SP_PROC_ARG_SLOTS)rb_raise(rb_eArgError,"too many block arguments");
    sp_int raw[SP_PROC_ARG_SLOTS];
    for(int i=0;i<argc;i++) {
        sp_RbVal v=sp_cext_rbval(argv[i]);_sp_proc_poly_args[i]=v;
        raw[i]=v.v.i;
    }
    return sp_cext_value(call_ruby_unlocked(0,NULL,sp_box_nil(),argc,NULL,current_block,raw));
}
VALUE rb_yield_splat(VALUE list) {
    long n=RARRAY_LEN(list);
    if(n>SP_PROC_ARG_SLOTS)rb_raise(rb_eArgError,"too many block arguments");
    VALUE values[SP_PROC_ARG_SLOTS];
    for(long i=0;i<n;i++)values[i]=rb_ary_entry(list,i);
    return rb_yield_values2((int)n,values);
}
VALUE rb_yield_block(RB_BLOCK_CALL_FUNC_ARGLIST(item,data)) {
    (void)item;(void)data;(void)blockarg;
    return rb_yield_values2(argc,argv);
}
VALUE rb_yield(VALUE v) { return rb_yield_values2(1,&v); }
VALUE rb_yield_values(int argc,...) {
    if(argc<0 || argc>SP_PROC_ARG_SLOTS)rb_raise(rb_eArgError,"too many block arguments");
    VALUE values[SP_PROC_ARG_SLOTS];va_list args;va_start(args,argc);
    for(int i=0;i<argc;i++)values[i]=va_arg(args,VALUE);va_end(args);
    return rb_yield_values2(argc,values);
}
/* sp_cext_invoke is defined below with sp_cext_init and sp_cext_allocate. */
#endif

#ifdef SP_CEXT
sp_RbVal (*sp_cext_dispatch_fn)(int, const char *, sp_RbVal, int, const sp_RbVal *, sp_Proc *);
typedef struct { sp_gc_frame_hdr h; sp_RbVal v[8]; } CextDispatchFrame;
enum { _sp_cext_dispatch_frame_ok = 1 / (offsetof(CextDispatchFrame, v) == sizeof(sp_gc_frame_hdr)) };
static VALUE dispatch(int kind, const char *key, VALUE receiver, int argc, const VALUE *args, sp_Proc *block) {
    if (!key) rb_raise(rb_eArgError, "unknown C extension dispatch name");
    if (!sp_cext_dispatch_fn) rb_raise(rb_eRuntimeError, "C extension dispatch hook is missing");
    if (argc < 0) rb_raise(rb_eArgError, "negative C extension call arity");
    if (argc && !args) rb_raise(rb_eArgError, "missing C extension arguments");
    if (argc == 0) {
        SP_GC_ROOT(block);
        return sp_cext_value(call_ruby_unlocked(kind, key, sp_cext_rbval(receiver), 0, NULL, block, NULL));
    }
    if (argc <= 8) {
        SP_GC_SAVE();
        SP_GC_ROOT(block);
        CextDispatchFrame sargs;
        sargs.h.nv = argc;
        sargs.h.np = 0;
        for (int i = 0; i < argc; i++) sargs.v[i] = sp_cext_rbval(args[i]);
        SP_GC_ROOT_FRAME(sargs);
        return sp_cext_value(call_ruby_unlocked(kind, key, sp_cext_rbval(receiver), argc, sargs.v, block, NULL));
    }
    SP_GC_ROOT(block);
    sp_PolyArray *boxed = sp_PolyArray_new_cap((sp_int)argc);
    SP_GC_ROOT(boxed);
    for (int i = 0; i < argc; i++) boxed->data[i] = sp_cext_rbval(args[i]);
    boxed->len = (sp_int)argc;
    return sp_cext_value(call_ruby_unlocked(kind, key, sp_cext_rbval(receiver), argc, boxed->data, block, NULL));
}
VALUE rb_class_new_instance_kw(int argc, const VALUE *argv, VALUE klass, int kw) {
    return dispatch(kw && argc > 0 ? 8 : 0, "new", klass, argc, argv, NULL);
}
/* The name of `id` as a dispatch key. A key ends at its first NUL, so a name
   that holds one would reach the method of its first part: no stub has it. */
static const char *dispatch_name(ID id, const char *error) {
    const char *name = required_id_name(id);
    if (strlen(name) != sp_str_byte_len(name)) sp_raise_cls(error, "C extension name contains a null byte");
    return name;
}
VALUE rb_funcallv(VALUE receiver, ID id, int argc, const VALUE *args) {
    const char *name = dispatch_name(id, "NoMethodError");
    /* Class.new in Init: the class the recorder declared for it */
    if (binding && argc <= 1 && receiver == rb_cClass && !strcmp(name, "new"))
        return rb_class_new(argc ? args[0] : rb_cObject);
    return dispatch(0, name, receiver, argc, args, NULL);
}
VALUE rb_each(VALUE receiver) { return dispatch(0, "each", receiver, 0, NULL, NULL); }
/* rb_apply: a send of the Array's elements, through the spread stub of
 * the name (a call with as many arguments as the Array holds) */
VALUE rb_struct_alloc(VALUE klass, VALUE values) {
    values = sp_cext_value(sp_cext_widen_array(sp_cext_rbval(values)));
    (void)array(values);
    return dispatch(11, "new", klass, 1, &values, current_block);
}
VALUE rb_funcall_passing_block(VALUE receiver, ID id, int argc, const VALUE *args) {
    return dispatch(0, dispatch_name(id, "NoMethodError"), receiver, argc, args, current_block);
}
VALUE rb_apply(VALUE receiver, ID id, VALUE list) {
    const char *name = dispatch_name(id, "NoMethodError");
    sp_RbVal args = sp_cext_rbval(list);
    if (args.tag != SP_TAG_OBJ || args.cls_id >= 0 || rb_type(list) != T_ARRAY)
        rb_raise(rb_eTypeError, "expected an Array");
    return dispatch(6, name, receiver, 1, &list, NULL);
}
VALUE rb_funcall(VALUE receiver, ID id, int argc, ...) {
    if (argc < 0) rb_raise(rb_eArgError, "negative C extension call arity");
    VALUE sargs[16];
    VALUE *args = argc ? sargs : NULL;
    VALUE *heap_args = NULL;
    SP_GC_SAVE();
    if (SP_UNLIKELY(argc > 16)) {
        heap_args = sp_gc_alloc((size_t)argc * sizeof(VALUE), NULL, NULL);
        if (!heap_args) rb_raise(rb_eNoMemError, "C argument allocation failed");
        _sp_gc_root_push((void **)&heap_args);
        args = heap_args;
    }
    va_list ap; va_start(ap, argc);
    for (int i = 0; i < argc; i++) args[i] = va_arg(ap, VALUE);
    va_end(ap); return rb_funcallv(receiver, id, argc, args);
}
/* A name without the @ ("-instances") is a hidden ivar, which no Ruby code
   reads (sp_cext_hidden_set); the rest are the object's own, reached
   through the program's ivar stubs. */
static int hidden_ivar(const char *name) { return name && name[0] && name[0] != '@'; }
VALUE rb_iv_get(VALUE receiver, const char *name) {
    if (hidden_ivar(name)) return sp_cext_value(sp_cext_hidden_get(sp_cext_rbval(receiver), (sp_sym)rb_intern(name)));
    return dispatch(1, name, receiver, 0, NULL, NULL);
}
VALUE rb_iv_set(VALUE receiver, const char *name, VALUE value) {
    if (hidden_ivar(name)) {
        sp_cext_hidden_set(sp_cext_rbval(receiver), (sp_sym)rb_intern(name), sp_cext_rbval(value));
        return value;
    }
    return dispatch(2, name, receiver, 1, &value, NULL);
}
VALUE rb_obj_instance_variables(VALUE receiver) {
    return dispatch(10, "instance_variables", receiver, 0, NULL, NULL);
}
VALUE rb_ivar_get(VALUE receiver, ID id) { return rb_iv_get(receiver, required_id_name(id)); }
VALUE rb_ivar_set(VALUE receiver, ID id, VALUE value) { return rb_iv_set(receiver, required_id_name(id), value); }
VALUE rb_ivar_defined(VALUE receiver, ID id) {
    const char *name = required_id_name(id);
    if (!hidden_ivar(name))
        rb_raise(rb_eNotImpError, "rb_ivar_defined of a Ruby instance variable (%s) is not supported", name ? name : "?");
    return sp_cext_hidden_defined(sp_cext_rbval(receiver), (sp_sym)id) ? Qtrue : Qfalse;
}
VALUE rb_io_print(int argc, const VALUE *argv, VALUE io) {
    if (!argc) rb_raise(rb_eNotImpError, "rb_io_print: the caller's $_ is unavailable");
    ID write = rb_intern("write");
    for (int i = 0; i < argc; i++) rb_funcall(io, write, 1, argv[i]);
    if (sp_ors) rb_funcall(io, write, 1, sp_cext_value(sp_box_str_new(sp_ors)));
    return Qnil;
}
static long init_constant_slot(VALUE receiver, ID id) {
    char *full = qualified(receiver, required_id_name(id));
    long slot = -1;
    for (size_t i = init_path_count; i-- > 0;) {
        if (strcmp(init_paths[i].path, full)) continue;
        slot = init_paths[i].slot >= 0 && init_paths[i].owner == binding ? init_paths[i].slot : -2;
        break;
    }
    free(full);
    return slot;
}
static VALUE constant_get(VALUE receiver, ID id, int inherit) {
    (void)class_name(receiver);
    /* The recorder answers constants defined in Init without a dispatch stub. */
    if (binding) {
        long slot = init_constant_slot(receiver, id);
        if (slot == -1 && inherit && receiver == rb_mKernel) {
            receiver = rb_cObject;
            slot = init_constant_slot(receiver, id);
        }
        if (slot >= 0) return binding->constants[slot];
    }
    return dispatch(3, dispatch_name(id, "NameError"), receiver, 0, NULL, NULL);
}
VALUE rb_const_get(VALUE receiver, ID id) { return constant_get(receiver, id, 1); }
VALUE rb_const_get_at(VALUE receiver, ID id) { return constant_get(receiver, id, 0); }
VALUE rb_eval_string(const char *code) { return dispatch(4, code, Qnil, 0, NULL, NULL); }
static VALUE protected_eval(VALUE code) { return rb_eval_string((const char *)code); }
VALUE rb_eval_string_protect(const char *code, int *state) {
    return rb_protect(protected_eval, (VALUE)code, state);
}
ID rb_intern2(const char *s, long len) {
    if (len < 0) rb_raise(rb_eArgError, "negative symbol length");
    if (len > 0 && !s) rb_raise(rb_eArgError, "missing symbol name");
    if (!sp_sym_intern_n_fn) sp_raise_cls("RuntimeError", "C extension symbol hook is missing");
    return (ID)sp_sym_intern_n_fn(len ? s : "", (size_t)len);
}
#endif

#ifdef SP_CEXT
typedef struct {
    rb_block_call_func_t callback;
    VALUE data;
    sp_RbVal held;
    int foreign, direct;   /* direct: rb_block_call's, whose data is its caller's */
    sp_cext_kept *kept;   /* the owner's list, where data is foreign */
    sp_cext_frame outer;
} CextCallback;
typedef struct { CextCallback base; void (*fn)(VALUE); } CextEndProc;
static void callback_scan(void *p) {
    sp_gc_mark(p);
    CextCallback *cap = p;
    sp_mark_rbval(cap->held);
    sp_gc_mark(cap->outer.block);
}
static void callback_free(void *p) { sp_cext_kept_release(((CextCallback *)p)->kept); }
extern SP_TLS int _sp_proc_kwpos;
/* The handles a callback with foreign data saved, held for who may read
   them: its owner, else the calls of C it runs under, on this Fiber and on
   those that resumed it. */
static void callback_keep(CextCallback *cap, sp_cext_arena_mark mark) {
    if (sp_cext_keep(cap->kept, mark, cap->direct)) return;
    int held = sp_cext_keep_calls(NULL, mark);
    sp_Fiber *root = sp_fiber_current;
    for (; root && root->resumer; root = root->resumer)
        if (root->resumer->exc_ctx)
            held |= sp_cext_keep_calls(&((sp_exc_ctx_t *)root->resumer->exc_ctx)->cext_arena, mark);
    if (!held && root && (root->thread_main || !root->stack)) sp_cext_keep_strays(mark);   /* (a Thread's root, the first one among them) */
}
static sp_int callback_trampoline(void *p, sp_int argc, sp_int *raw) {
    (void)raw;
    _sp_proc_kwpos = 0;   /* C receives keywords as a Hash. */
    const int entry_roots = sp_gc_nroots;
    CextCallback *cap = p;
    SP_GC_ROOT(cap);
    cext_check_room();
    sp_cext_lock();
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    sp_cext_frame saved = sp_cext_current_frame;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm();
        sp_cext_current_frame = saved;
        if (cap->foreign) callback_keep(cap, mark);
        sp_cext_arena_restore(mark);
        sp_gc_nroots = entry_roots;
        sp_cext_unlock();
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    /* (the unwind to this frame leaves the arena for the landing to keep) */
    if (cap->foreign) sp_exc_cextmark[sp_exc_top - 1].handles = SP_CEXT_KEEP_PINS;
    if (argc < 0 || argc > SP_PROC_ARG_SLOTS) rb_raise(rb_eArgError, "too many callback arguments");
    sp_cext_current_frame = cap->outer;
    VALUE argv[SP_PROC_ARG_SLOTS];
    for (int i = 0; i < argc; i++) argv[i] = sp_cext_value(sp_cext_widen_array(_sp_proc_poly_args[i]));
    VALUE yielded = argc ? argv[0] : Qnil;
    VALUE data = cap->held.tag == SP_TAG_NIL ? cap->data : sp_cext_value(cap->held);
    VALUE result = Qnil;
    if (!cap->callback) ((CextEndProc *)cap)->fn(data);
    else result = cap->callback(yielded, data, (int)argc, argv, Qnil);
    sp_RbVal boxed = sp_cext_rbval(result);
    sp_exc_disarm();
    sp_cext_current_frame = saved;
    /* The owner may read a VALUE stored in the callback's C struct. */
    if (cap->foreign) callback_keep(cap, mark);
    sp_cext_arena_restore(mark);
    sp_cext_unlock();
    _sp_proc_poly_ret = boxed;
    return boxed.v.i;
}
void rb_set_end_proc(void (*fn)(VALUE), VALUE data) {
    CextEndProc *cap = sp_gc_alloc(sizeof(*cap), NULL, callback_scan);
    SP_GC_ROOT(cap);
    cap->base = (CextCallback){NULL, data, SPECIAL_CONST_P(data) ? sp_box_nil() : sp_cext_rbval(data), 0, 0, NULL, {NULL, 0}};
    cap->fn = fn;
    sp_Proc *block = sp_proc_new_meta((void *)callback_trampoline, cap, callback_scan, 0, FALSE, 0, NULL, NULL);
    SP_GC_ROOT(block);
    dispatch(4, "at_exit(&block)", Qnil, 0, NULL, block);
}
sp_RbVal (*sp_cext_catch_fn)(sp_RbVal, sp_RbVal (*)(void *), void *);
void (*sp_cext_throw_fn)(sp_RbVal, sp_RbVal);
/* The caller can read handles stored through data after the catch. */
typedef struct { rb_block_call_func_t fn; VALUE tag, data; } CatchBody;
static sp_RbVal catch_body(void *p) {
    CatchBody *body = p;
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    mark.handles = SP_CEXT_KEEP_PINS;
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_cext_arena_restore(mark); sp_gc_nroots = roots;
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    sp_exc_cextmark[sp_exc_top - 1].handles = SP_CEXT_KEEP_PINS;
    VALUE result = body->fn(body->tag, body->data, 0, NULL, Qnil);
    sp_RbVal value = sp_cext_rbval(result);
    sp_exc_disarm(); sp_cext_arena_restore(mark);
    return value;
}
static sp_RbVal catch_under(sp_RbVal tag, sp_RbVal (*fn)(void *), void *p) {
    if (!sp_cext_catch_fn || !sp_cext_throw_fn) rb_raise(rb_eRuntimeError, "C extension catch hook is missing");
    return sp_cext_catch_fn(tag, fn, p);
}
VALUE rb_catch_obj(VALUE tag, rb_block_call_func_t fn, VALUE data) {
    CatchBody body = {fn, tag, data};
    return sp_cext_value(catch_under(sp_cext_rbval(tag), catch_body, &body));
}
VALUE rb_catch(const char *tag, rb_block_call_func_t fn, VALUE data) {
    return rb_catch_obj(ID2SYM(rb_intern(tag)), fn, data);
}
void rb_throw_obj(VALUE tag, VALUE value) {
    if (!sp_cext_throw_fn) rb_raise(rb_eRuntimeError, "C extension catch hook is missing");
    sp_cext_throw_fn(sp_cext_rbval(tag), sp_cext_rbval(value));
    abort();
}
void rb_throw(const char *tag, VALUE value) {
    rb_throw_obj(ID2SYM(rb_intern(tag)), value);
}
/* rb_block_call runs its call under a catch whose tag is the block call
 * itself, so rb_iter_break leaves the iteration as a Ruby break does: the
 * ensures between run, and rb_block_call returns the break value. */
typedef struct IterCall {
    VALUE receiver; const char *name; int argc; const VALUE *argv; sp_Proc *block;
    sp_RbVal tag; struct IterCall *outer;
} IterCall;
static SP_TLS IterCall *iteration;
static sp_RbVal iterate(void *p) {
    IterCall *call = p;
    return sp_cext_rbval(dispatch(0, call->name, call->receiver, call->argc, call->argv, call->block));
}
static sp_Proc *callback_proc(rb_block_call_func_t fn, VALUE data) {
    CextCallback *cap = sp_gc_alloc(sizeof(*cap), callback_free, callback_scan);
    SP_GC_ROOT(cap);
    cap->callback = fn; cap->data = data; cap->outer = sp_cext_current_frame; cap->direct = 0;
    int handle = !SPECIAL_CONST_P(data) && sp_cext_handle_p(data);
    /* a 4-byte-aligned address reads as a Symbol where pointers are 32 bits */
    cap->foreign = !handle && (!SPECIAL_CONST_P(data) || (sizeof(void *) == 4 && SYMBOL_P(data)));
    cap->held = handle ? sp_cext_rbval(data) : sp_box_nil();
    cap->kept = cap->foreign ? sp_cext_kept_current() : NULL;
    return sp_proc_new_meta((void *)callback_trampoline, cap, callback_scan, -1, FALSE, 0, NULL, NULL);
}
VALUE rb_proc_new(rb_block_call_func_t fn, VALUE data) {
    return sp_cext_value(sp_box_obj(callback_proc(fn, data), SP_BUILTIN_PROC));
}
VALUE rb_block_call(VALUE receiver, ID id, int argc, const VALUE *argv, rb_block_call_func_t fn, VALUE data) {
    if (!fn) return rb_funcallv(receiver, id, argc, argv);
    const char *name = dispatch_name(id, "NoMethodError");
    sp_Proc *block = callback_proc(fn, data);
    SP_GC_ROOT(block);
    ((CextCallback *)block->cap)->direct = 1;
    sp_RbVal tag = sp_box_obj(block->cap, SP_BUILTIN_OBJECT);
    IterCall call = {receiver, name, argc, argv, block, tag, iteration};
    IterCall *volatile outer = iteration;
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); iteration = outer; sp_gc_nroots = roots;
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    iteration = &call;
    sp_RbVal result = catch_under(tag, iterate, &call);
    sp_exc_disarm(); iteration = outer;
    return sp_cext_value(result);
}
void rb_iter_break_value(VALUE value) {
    if (!iteration) sp_raise_cls("LocalJumpError", "break from proc-closure");
    sp_cext_throw_fn(iteration->tag, sp_cext_rbval(value));
    abort();
}
void rb_iter_break(void) { rb_iter_break_value(Qnil); }
#endif

#ifdef SP_CEXT
extern const char *sp_poly_inspect(sp_RbVal);
VALUE rb_to_symbol(VALUE v) {
    if(SYMBOL_P(v))return v;
    VALUE name=rb_check_string_type(v);
    if(!NIL_P(name))return rb_str_intern(name);
    const char *text=sp_poly_inspect(sp_cext_rbval(v));
    SP_GC_ROOT_STR(text);
    rb_raise(rb_eTypeError,"%s is not a symbol nor a string",text);
}
VALUE rb_str_intern(VALUE v) {
    sp_RbVal r = sp_cext_rbval(v);
    if (sp_rbval_is_string(r)) {
        const char *bytes = sp_rbval_string_bytes(r);
        return ID2SYM(rb_intern2(bytes, (long)sp_str_byte_len(bytes)));
    }
    sp_String *s = string(v);
    return ID2SYM(rb_intern2(s->data, (long)s->len));
}
/* SYM2ID in the retained objects, compiled for the recorder's scan */
ID sp_cext_scanned_sym2id(VALUE v) {
    if(!SYMBOL_P(v))rb_check_type(v,T_SYMBOL);
    return SYM2ID(v);
}
#endif

#ifdef SP_CEXT
void sp_cext_init(sp_cext_extension *extension) {
    cext_check_room();
    sp_cext_lock();
    if (SP_LIKELY(extension->initialized)) { sp_cext_unlock(); return; }
    const int roots = sp_gc_nroots;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_gc_nroots = roots; sp_cext_unlock();
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    sp_cext_init_locked(extension);
    sp_exc_disarm(); sp_cext_unlock();
    return;
}
#endif

#ifdef SP_CEXT
void *sp_cext_allocate(sp_cext_extension *ext,int slot,int cls) {
    cext_check_room();
    sp_cext_lock();
    const int roots = sp_gc_nroots;
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    const size_t call = sp_cext_call_enter();
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm(); sp_cext_call_leave(call); sp_cext_arena_restore(mark); sp_gc_nroots = roots; sp_cext_unlock();
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    /* rb_undef_alloc_func: no slot, as CRuby's allocator-undefined class */
    if (slot < 0) rb_raise(rb_eTypeError, "allocator undefined for %s", sp_obj_cls_name_fn ? sp_obj_cls_name_fn(cls) : "class");
    if (SP_UNLIKELY(!ext->initialized)) sp_cext_init_locked(ext);
    sp_RbVal k = {SP_TAG_CLASS, cls, {.i = cls}};
    VALUE obj = ((VALUE (*)(VALUE))ext->functions[slot])(sp_cext_value(k));
    sp_RbVal r = sp_cext_rbval(obj);
    if (r.tag != SP_TAG_OBJ || !r.v.p || r.cls_id != cls) rb_raise(rb_eTypeError, "allocator returned the wrong class");
    void *result = r.v.p;
    sp_exc_disarm(); sp_cext_call_leave(call); sp_cext_arena_restore(mark); sp_cext_unlock();
    return result;
}
#endif

#ifdef SP_CEXT
sp_RbVal sp_cext_invoke(sp_cext_extension *ext,int slot,int arity,sp_RbVal self,sp_PolyArray *args,sp_Proc *block) {
    const int entry_roots = sp_gc_nroots;
    SP_GC_ROOT_RBVAL(self); SP_GC_ROOT(args); SP_GC_ROOT(block);
    cext_check_room();
    sp_cext_lock();
    /* no exception is in flight where Ruby calls a C method: rb_errinfo()
       answers nil, as CRuby's does once a rescue is done, rather than the
       exception a C raise left (sqlite3's step() re-raised the last one) */
    if (SP_UNLIKELY(sp_cext_errinfo != Qnil)) sp_cext_set_errinfo(Qnil);
    const int body_roots = sp_gc_nroots;
    sp_cext_arena_mark mark = sp_cext_arena_enter();
    const size_t call = sp_cext_call_enter();
    sp_cext_frame saved = sp_cext_current_frame;
    jmp_buf frame;
    if (setjmp(frame) != 0) {
        CextExit left = cext_exit_take();
        sp_exc_disarm();
        sp_cext_current_frame = saved;
        sp_cext_call_leave(call);
        sp_cext_arena_restore(mark);
        sp_gc_nroots = entry_roots;
        sp_cext_unlock();
        cext_exit_resume(left);
    }
    sp_exc_arm(frame);
    if (SP_UNLIKELY(!ext->initialized)) sp_cext_init_locked(ext);
    sp_cext_current_frame = (sp_cext_frame){block, ext->method_ids ? ext->method_ids[slot] : 0, ext, slot, Qnil};
    int argc = args ? (int)args->len : 0;
    if (arity >= 0 && argc != arity) {
        rb_raise(rb_eArgError, "wrong number of arguments (given %d, expected %d)", argc, arity);
    }
    VALUE sargv[16];
    VALUE *argv = NULL;
    VALUE *heap_argv = NULL;
    if (argc > 0 && arity != -2) {
        if (SP_UNLIKELY(argc > 16)) {
            heap_argv = sp_gc_alloc((size_t)argc * sizeof(VALUE), NULL, NULL);
            if (!heap_argv) rb_raise(rb_eNoMemError, "C argument allocation failed");
            _sp_gc_root_push((void **)&heap_argv);
            argv = heap_argv;
        } else {
            argv = sargv;
        }
        for (int i = 0; i < argc; i++) argv[i] = sp_cext_value(args->data[i]);
    }
    VALUE recv = sp_cext_value(self), result = Qnil;
    sp_cext_current_frame.self = recv;
    VALUE (*fn)(ANYARGS) = ext->functions[slot];
    if (arity == -1) result = ((VALUE (*)(int,VALUE *,VALUE))fn)(argc, argv, recv);
    else if (arity == -2) result = ((VALUE (*)(VALUE,VALUE))fn)(recv, sp_cext_value(sp_box_poly_array(args)));
    else switch (arity) {
    case 0: result = ((VALUE (*)(VALUE))fn)(recv); break;
    case 1: result = ((VALUE (*)(VALUE, VALUE))fn)(recv, argv[0]); break;
    case 2: result = ((VALUE (*)(VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1]); break;
    case 3: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2]); break;
    case 4: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3]); break;
    case 5: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4]); break;
    case 6: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5]); break;
    case 7: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6]); break;
    case 8: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]); break;
    case 9: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8]); break;
    case 10: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9]); break;
    case 11: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10]); break;
    case 12: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11]); break;
    case 13: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12]); break;
    case 14: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12], argv[13]); break;
    case 15: result = ((VALUE (*)(VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE, VALUE))fn)(recv, argv[0], argv[1], argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9], argv[10], argv[11], argv[12], argv[13], argv[14]); break;
    default: rb_raise(rb_eArgError, "unsupported C method arity");
    }
    sp_exc_disarm();
    sp_cext_current_frame = saved;
    sp_RbVal value = sp_cext_rbval(result);
    sp_cext_call_leave(call);
    sp_cext_arena_restore(mark);
    sp_gc_nroots = body_roots;
    sp_cext_unlock();
    return value;
}
/* super from a C method: the method of its name the extension defined on
 * the nearest ancestor, which the compiler recorded beside the slot (a
 * Ruby-defined super method is not reached from C) */
VALUE rb_call_super(int argc,const VALUE *argv) {
    const sp_cext_frame *call=&sp_cext_current_frame;
    if(!call->ext)sp_raise_cls("RuntimeError","super called outside of method");
    const int *super=call->ext->supers ? &call->ext->supers[2*call->slot] : NULL;
    if(!super || super[0]<0)rb_raise(rb_eNotImpError,"rb_call_super of a method the extension did not define on an ancestor is not supported");
    if(argc<0)rb_raise(rb_eArgError,"negative argument count");
    const int roots=sp_gc_nroots;
    sp_PolyArray *args=sp_PolyArray_new();
    SP_GC_ROOT(args);
    for(int i=0;i<argc;i++)sp_PolyArray_push(args,sp_cext_rbval(argv[i]));
    sp_RbVal r=sp_cext_invoke(call->ext,super[0],super[1],sp_cext_rbval(call->self),args,current_block);
    sp_gc_nroots=roots;
    return sp_cext_value(r);
}
#endif
