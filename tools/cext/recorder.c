/* Standalone definition recorder, never part of the program runtime. */
#include "ruby.h"
#include "ruby/encoding.h"
#include "ruby/io.h"
#include "ruby/thread.h"
#include "recorder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef struct Node {
    char *name, *bytes;
    size_t length;
    int module, frozen, exported, exposed, opaque, structure;
    char *superclass;
    unsigned index;
    struct Node *next;
    struct Binding *constants;
    int builtin;
} Node;
typedef struct Binding {
    char *name;
    VALUE value;
    struct Binding *next;
} Binding;
static const char *extension;
static FILE *events;
static Node *nodes;
static unsigned node_index;
static unsigned function_index;
static char **symbols;
static size_t symbol_count;
static unsigned anonymous_index;
#define SP_CEXT_DEFINE(var, name, module) VALUE var;
SP_CEXT_BUILTINS(SP_CEXT_DEFINE)
#undef SP_CEXT_DEFINE
VALUE rb_eException, rb_eStandardError, rb_eRuntimeError, rb_eTypeError;
VALUE rb_eArgError, rb_eRangeError, rb_eNoMemError, rb_eSystemCallError;
VALUE rb_eNotImpError, rb_eLoadError, rb_eNameError;
VALUE rb_eEOFError, rb_eFrozenError;
#define SP_CEXT_DEFINE_ERROR(var, name) VALUE var;
SP_CEXT_STANDARD_ERRORS(SP_CEXT_DEFINE_ERROR)
#undef SP_CEXT_DEFINE_ERROR

static void refuse(const char *api, const char *why) SP_CEXT_NORETURN;
static void refuse(const char *api, const char *why) {
    fprintf(stderr, "spinel cext: %s: %s: %s\n", extension, api, why);
    exit(2);
}
void sp_cext_record_external(const char *name) { refuse(name,"native library calls are not allowed during Init"); }
static void *alloc(size_t n) {
    void *p = calloc(1, n);
    if (!p) refuse("recorder", "out of memory");
    return p;
}
static char *copy(const char *s) {
    if (!s) refuse("recorder", "null name");
    char *p = alloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}
/* Encode bytes explicitly, including NUL and non-ASCII, for a locale- and
 * pointer-independent JSON format. String constants carry hex separately. */
static void quoted(FILE *f, const char *s) {
    if (!s) refuse("recorder", "null metadata string");
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 127) refuse("recorder", "only ASCII metadata names are supported");
        if (*p == '"' || *p == '\\') fprintf(f, "\\%c", *p);
        else if (*p < 32 || *p >= 127) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}
static Node *node(VALUE v, const char *api) {
    if (SPECIAL_CONST_P(v) || !v) refuse(api, "expected a recorded class, module or string");
    for (Node *n = nodes; n; n = n->next) if ((VALUE)n == v) return n;
    refuse(api, "unknown recorder VALUE");
}
static Node *owner(VALUE v, const char *api) {
    Node *n = node(v, api);
    if (!n->name) refuse(api, "expected a recorded class or module");
    return n;
}
static Binding *binding(VALUE o, const char *name) {
    for (Binding *b = owner(o,"definition")->constants; b; b=b->next)
        if (!strcmp(b->name,name)) return b;
    return NULL;
}
static void bind(VALUE o, const char *name, VALUE value) {
    Node *n = owner(o,"definition");
    Binding *b = binding(o,name);
    if (!b) {
        b=alloc(sizeof(*b)); b->name=copy(name);
        b->next=n->constants; n->constants=b;
    }
    b->value=value;
}
static void constant_name(const char *name) {
    if (!name || !*name || *name < 'A' || *name > 'Z')
        refuse("definition", "only ASCII constant names are supported");
    for (const unsigned char *p=(const unsigned char *)name; *p; p++)
        if (!((*p>='A' && *p<='Z') || (*p>='a' && *p<='z') || (*p>='0' && *p<='9') || *p=='_'))
            refuse("definition", "only ASCII constant names are supported");
}
static Node *new_node(void) {
    Node *n = alloc(sizeof(*n));
    n->next = nodes; nodes = n; n->index = node_index++;
    return n;
}
static VALUE named(const char *name, int module) {
    for (Node *n = nodes; n; n = n->next) if (n->name && !strcmp(n->name, name)) {
        if(n->module==-1)n->module=module;
        if (n->module != module) refuse("rb_define_class/module", "class/module kind mismatch");
        return (VALUE)n;
    }
    Node *n = new_node();
    n->name = copy(name); n->module = module;
    return (VALUE)n;
}
/* The declarations make a class from rb_struct_define as `Struct.new(...)`, where nothing else Init defines on
 * it, under it or from it would land. */
static void plain(VALUE v, const char *api) {
    if (owner(v, api)->structure) refuse(api, "a class from rb_struct_define takes no definitions, constants or subclasses");
}
static void event(const char *kind, VALUE v) {
    fputs("{\"kind\":", events); quoted(events, kind);
    fputs(",\"owner\":", events); quoted(events, owner(v, kind)->name);
}
static void field(const char *key, const char *value) {
    fprintf(events, ",\"%s\":", key); quoted(events, value);
}
static void end(void) { fputs("}\n", events); }
void sp_cext_record_begin(const char *name) {
    extension = name;
    events = tmpfile();
    if (!events) refuse("recorder", "cannot create event spool");
#define BUILTIN(var, name, module) var = named(name, module)
#define SP_CEXT_INIT(var, name, module) BUILTIN(var, name, module);
    SP_CEXT_BUILTINS(SP_CEXT_INIT)
#undef SP_CEXT_INIT
    BUILTIN(rb_eException, "Exception", 0); BUILTIN(rb_eStandardError, "StandardError", 0);
    BUILTIN(rb_eRuntimeError, "RuntimeError", 0); BUILTIN(rb_eTypeError, "TypeError", 0);
    BUILTIN(rb_eArgError, "ArgumentError", 0); BUILTIN(rb_eRangeError, "RangeError", 0);
    BUILTIN(rb_eNoMemError, "NoMemoryError", 0); BUILTIN(rb_eSystemCallError, "SystemCallError", 0);
    BUILTIN(rb_eNameError, "NameError", 0);
    BUILTIN(rb_eNotImpError, "NotImplementedError", 0);
    BUILTIN(rb_eLoadError, "LoadError", 0);
    BUILTIN(rb_eEOFError, "EOFError", 0); BUILTIN(rb_eFrozenError, "FrozenError", 0);
#define SP_CEXT_INIT_ERROR(var, name) BUILTIN(var, name, 0);
    SP_CEXT_STANDARD_ERRORS(SP_CEXT_INIT_ERROR)
#undef SP_CEXT_INIT_ERROR
#undef BUILTIN
    for (Node *n=nodes; n; n=n->next) { n->builtin=1; bind(rb_cObject,n->name,(VALUE)n); }
}
void sp_cext_record_finish(void) {
    if (fflush(events) || fseek(events, 0, SEEK_SET)) refuse("recorder", "event spool failed");
    int c;
    while ((c = fgetc(events)) != EOF) fputc(c, stdout);
    if (ferror(events) || fflush(stdout)) refuse("recorder", "output failed");
    fclose(events);
    while (nodes) {
        Node *next = nodes->next;
        while (nodes->constants) {
            Binding *b=nodes->constants; nodes->constants=b->next; free(b->name); free(b);
        }
        free(nodes->name); free(nodes->bytes); free(nodes->superclass); free(nodes); nodes=next;
    }
    for (size_t i=0; i<symbol_count; i++) free(symbols[i]);
    free(symbols);
}
static VALUE define(VALUE outer, const char *name, VALUE super, int module) {
    constant_name(name);
    plain(outer,"rb_define_class/module");
    if (!module) plain(super,"rb_define_class/module");
    const char *prefix = owner(outer, "rb_define_class/module")->name;
    size_t size = strlen(prefix) + strlen(name) + 3;
    char *full = alloc(size);
    if (outer == rb_cObject) strcpy(full, name);
    else snprintf(full, size, "%s::%s", prefix, name);
    Binding *existing = binding(outer,name);
    if (existing) {
        Node *n=owner(existing->value,"rb_define_class/module");
        if (n->builtin) refuse("rb_define_class/module","reopening builtin definitions is outside the recorder subset");
        if (strcmp(n->name,full)) refuse("rb_define_class/module","definitions through constant aliases are outside the recorder subset");
    }
    VALUE v = named(full, module); free(full);
    bind(outer,name,v);
    event(module ? "module" : "class", outer); field("name", name);
    field("path", owner(v, "definition")->name);
    if (!module) {
        Node *s = owner(super, "rb_define_class");
        if (s->module == 1) refuse("rb_define_class", "superclass must be a class");
        Node *klass = owner(v,"rb_define_class");
        if (klass->superclass && strcmp(klass->superclass,s->name)) refuse("rb_define_class","superclass mismatch when reopening class");
        if (!klass->superclass) klass->superclass=copy(s->name);
        field("superclass", s->name);
    }
    end(); return v;
}
VALUE rb_define_class(const char *n, VALUE s) { return define(rb_cObject, n, s, 0); }
VALUE rb_obj_alloc(VALUE klass) {
    if(klass!=rb_cObject)refuse("rb_obj_alloc","only plain Object allocation is supported during Init");
    Node *n=new_node();n->opaque=T_OBJECT;return (VALUE)n;
}
VALUE rb_define_class_under(VALUE o, const char *n, VALUE s) { return define(o, n, s, 0); }
VALUE rb_define_module(const char *n) { return define(rb_cObject, n, Qnil, 1); }
VALUE rb_define_module_under(VALUE o, const char *n) { return define(o, n, Qnil, 1); }
static void method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a, const char *scope, const char *visibility) {
    if (!f || a < -2) refuse("rb_define_method", "unsupported function or arity");
    event("method", o); field("name", n); field("scope", scope); field("visibility", visibility);
    fprintf(events, ",\"arity\":%d,\"function\":%u", a, function_index++); end();
}
void rb_define_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_method"); method(o,n,f,a,"instance","public"); }
void rb_define_protected_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_protected_method"); method(o,n,f,a,"instance","protected"); }
void rb_define_private_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_private_method"); method(o,n,f,a,"instance","private"); }
void rb_define_singleton_method(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) { plain(o,"rb_define_singleton_method"); method(o,n,f,a,"singleton","public"); }
void rb_define_module_function(VALUE o, const char *n, VALUE (*f)(ANYARGS), int a) {
    plain(o,"rb_define_module_function");
    method(o,n,f,a,"instance","private"); method(o,n,f,a,"singleton","public");
}
void rb_define_alloc_func(VALUE o, VALUE (*f)(VALUE)) {
    plain(o,"rb_define_alloc_func");
    if (!f) refuse("rb_define_alloc_func", "null allocator");
    event("allocator",o); fprintf(events, ",\"function\":%u", function_index++); end();
}
void rb_define_alias(VALUE o, const char *n, const char *old) { plain(o,"rb_define_alias"); event("alias",o); field("name",n); field("original",old); end(); }
void rb_define_attr(VALUE o, const char *n, int r, int w) { plain(o,"rb_define_attr"); 
    event("attribute",o); field("name",n); fprintf(events, ",\"read\":%s,\"write\":%s",r?"true":"false",w?"true":"false"); end();
}
void rb_prepend_module(VALUE o, VALUE m) {
    plain(o,"rb_prepend_module");
    event("prepend",o); field("module",owner(m,"rb_prepend_module")->name); end();
}
void rb_include_module(VALUE o, VALUE m) { plain(o,"rb_include_module"); event("include",o); field("module",owner(m,"rb_include_module")->name); end(); }
void rb_extend_object(VALUE o, VALUE m) { plain(o,"rb_extend_object"); event("extend",o); field("module",owner(m,"rb_extend_object")->name); end(); }
void rb_undef_method(VALUE o, const char *n) { plain(o,"rb_undef_method"); event("undef_method",o); field("name",n); end(); }
void rb_undef_alloc_func(VALUE o) {
    plain(o,"rb_undef_alloc_func");
    if (owner(o,"rb_undef_alloc_func")->module == 1) refuse("rb_undef_alloc_func","expected a class");
    event("undef_allocator",o); end();
}
/* Keep ordinary IDs above the character IDs used by compiled extensions. */
static const char *const operators[128] = {
    ['+']="+", ['-']="-", ['*']="*", ['/']="/", ['%']="%", ['<']="<", ['>']=">",
    ['!']="!", ['~']="~", ['^']="^", ['&']="&", ['|']="|", ['`']="`"
};
ID rb_intern(const char *s) {
    unsigned ch = (unsigned char)s[0];
    if (ch < 128 && operators[ch] && !s[1]) return ch;
    for (size_t i=0;i<symbol_count;i++) if (!strcmp(s,symbols[i])) return i+128;
    char **next = realloc(symbols,(symbol_count+1)*sizeof(*next));
    if (!next) refuse("rb_intern","out of memory");
    symbols=next; symbols[symbol_count++]=copy(s); return symbol_count+127;
}
const char *rb_id2name(ID id) {
    if (id < 128 && operators[id]) return operators[id];
    return id>=128 && id-128<symbol_count ? symbols[id-128] : NULL;
}
static const char *required_id_name(ID id) {
    const char *name=rb_id2name(id);
    if (!name) refuse("rb_id2name","unknown ID");
    return name;
}
VALUE rb_str_new(const char *s, long len) {
    if (len < 0) refuse("rb_str_new","invalid string");
    Node *n=new_node(); n->length=(size_t)len; n->bytes=alloc((size_t)len+1);
    if (s && len) memcpy(n->bytes,s,(size_t)len); return (VALUE)n;
}
VALUE rb_str_new_cstr(const char *s) { return rb_str_new(s,(long)strlen(s)); }
/* Not refused as runtime state: the bridge's own Init makes the value (UTF-8 there); this records the bytes. */
VALUE rb_utf8_str_new(const char *s, long len) { return rb_str_new(s,len); }
VALUE rb_utf8_str_new_cstr(const char *s) { return rb_str_new_cstr(s); }
VALUE rb_str_freeze(VALUE v) { Node *n = node(v,"rb_str_freeze"); if (n->name || n->opaque) refuse("rb_str_freeze","expected string"); if (n->exported && !n->frozen) refuse("rb_str_freeze","freeze string constants before defining them"); n->frozen=1; return v; }
void rb_const_set(VALUE owner,ID id,VALUE value) {
    rb_define_const(owner,rb_id2name(id),value);
}
void rb_define_const(VALUE o, const char *n, VALUE v) {
    plain(o,"rb_define_const");
    constant_name(n);
    bind(o,n,v);
    event("constant",o); field("name",n); fputs(",\"value\":{\"type\":",events);
    if (FIXNUM_P(v)) { quoted(events,"integer"); fprintf(events,",\"value\":%lld",(long long)FIX2LONG(v)); }
    else if (v==Qnil) quoted(events,"nil");
    else if (v==Qtrue || v==Qfalse) { quoted(events,"boolean"); fprintf(events,",\"value\":%s",v==Qtrue?"true":"false"); }
    else if (SYMBOL_P(v)) { quoted(events,"symbol"); field("value",required_id_name(SYM2ID(v))); }
    else {
        Node *x=node(v,"rb_define_const"); x->exported=1;
        if (x->exposed) refuse("rb_define_const","cannot record exposed string bytes");
        if (x->opaque==T_OBJECT) refuse("rb_define_const","opaque Object constants are outside the recorder subset");
        if (x->opaque) quoted(events,"object");
        else if (x->name) { quoted(events,"reference"); field("value",x->name); }
        else { quoted(events,"string"); fputs(",\"hex\":\"",events); for(size_t i=0;i<x->length;i++) fprintf(events,"%02x",(unsigned char)x->bytes[i]); fputc('"',events); fprintf(events, ",\"object\":%u,\"frozen\":%s", x->index, x->frozen ? "true" : "false"); }
    }
    fputc('}',events); end();
}
void rb_gc_register_address(VALUE *v) { (void)v; }
void rb_gc_unregister_address(VALUE *v) { (void)v; }
void rb_global_variable(VALUE *v) { (void)v; }
void rb_gc_register_mark_object(VALUE v) { (void)v; }
void rb_ext_ractor_safe(bool safe) { (void)safe; }
/* Class.new during Init (sqlite3's aggregator wrappers): a class the
 * program's declarations name after the extension and the order of the call,
 * which the bridge names the same way (lib/sp_cext_bridge.c rb_class_new) */
VALUE rb_class_new(VALUE super) {
    char name[256];
    snprintf(name, sizeof name, "SpinelCextAnonymous_%s_%u", extension, anonymous_index++);
    return define(rb_cObject, name, super, 0);
}
#define DENIED(api) refuse(api,"Ruby execution or runtime state is not allowed during Init")
int rb_is_const_id(ID id) { (void)id;DENIED("rb_is_const_id"); }
int rb_is_global_id(ID id) { (void)id;DENIED("rb_is_global_id"); }
int rb_is_instance_id(ID id) { (void)id;DENIED("rb_is_instance_id"); }
int rb_is_class_id(ID id) { (void)id;DENIED("rb_is_class_id"); }
int rb_is_local_id(ID id) { (void)id;DENIED("rb_is_local_id"); }
int rb_is_attrset_id(ID id) { (void)id;DENIED("rb_is_attrset_id"); }
/* rb_struct_define(NULL, members..., NULL): a class under a generated name, as Class.new's, and its members */
VALUE rb_struct_define(const char *name, ...) {
    if (name) refuse("rb_struct_define","a named Struct under Struct:: is not supported");
    char anonymous[256];
    snprintf(anonymous, sizeof anonymous, "SpinelCextAnonymous_%s_%u", extension, anonymous_index++);
    VALUE v = named(anonymous, 0);
    bind(rb_cObject, anonymous, v);
    owner(v, "rb_struct_define")->structure = 1;
    event("struct", rb_cObject); field("path", anonymous); fputs(",\"members\":[", events);
    va_list ap; va_start(ap, name);
    const char *member;
    for (int i = 0; (member = va_arg(ap, const char *)); i++) { if (i) fputc(',', events); quoted(events, member); }
    va_end(ap);
    fputc(']', events); end();
    return v;
}
VALUE rb_struct_alloc(VALUE klass,VALUE values) { (void)klass;(void)values;DENIED("rb_struct_alloc"); }
VALUE rb_struct_new(VALUE klass, ...) { (void)klass;DENIED("rb_struct_new"); }
VALUE sp_cext_struct_get(VALUE v, int i) { (void)v;(void)i;DENIED("RSTRUCT_GET"); }
VALUE rb_funcall(VALUE v, ID id, int argc, ...) {
    /* the one send Init may make: Class.new, with or without a superclass */
    if (v == rb_cClass && argc <= 1 && !strcmp(required_id_name(id), "new")) {
        VALUE super = rb_cObject;
        if (argc == 1) { va_list ap; va_start(ap, argc); super = va_arg(ap, VALUE); va_end(ap); }
        return rb_class_new(super);
    }
    DENIED("rb_funcall");
}
VALUE rb_apply(VALUE v, ID id, VALUE args) { (void)v;(void)id;(void)args;DENIED("rb_apply"); }
VALUE rb_const_get_at(VALUE value,ID id) {
    const char *name=required_id_name(id);constant_name(name);
    Binding *existing=binding(value,name);
    if(existing)return existing->value;
    Node *parent=owner(value,"rb_const_get");
    size_t length=strlen(parent->name)+strlen(name)+3;
    char *full=alloc(length);
    if(value==rb_cObject)strcpy(full,name);
    else snprintf(full,length,"%s::%s",parent->name,name);
    Node *reference=new_node();reference->name=full;reference->module=-1;
    bind(value,name,(VALUE)reference);
    event("reference",value);field("path",full);end();
    return (VALUE)reference;
}
VALUE rb_const_get(VALUE value,ID id) {
    if (value == rb_mKernel && !binding(value, rb_id2name(id))) value = rb_cObject;
    return rb_const_get_at(value, id);
}
/* From the extension's own definitions and the builtins it knows, never from
 * the program's Ruby: the run-time bridge answers from the same facts, so
 * both runs of Init take the same path and define the same things. */
int rb_const_defined_at(VALUE value,ID id) {
    const char *name=rb_id2name(id);constant_name(name);
    return binding(value,name)!=NULL;
}
int rb_const_defined(VALUE value,ID id) {
    const char *name=required_id_name(id);constant_name(name);
    if(binding(value,name))return 1;
    Binding *b=binding(rb_cObject,name);
    return b && owner(b->value,"rb_const_defined")->builtin;
}
VALUE rb_eval_string_protect(const char *s, int *state) { (void)s;(void)state;DENIED("rb_eval_string_protect"); }
VALUE rb_eval_string(const char *s) { (void)s;DENIED("rb_eval_string"); }
VALUE rb_str_format(int argc, const VALUE *argv, VALUE fmt) {
    (void)argc; (void)argv; (void)fmt; DENIED("rb_str_format");
}
VALUE rb_sprintf(const char *fmt, ...) { (void)fmt; DENIED("rb_sprintf"); }
VALUE rb_vsprintf(const char *fmt, va_list ap) { (void)fmt; (void)ap; DENIED("rb_vsprintf"); }
VALUE rb_str_catf(VALUE v, const char *fmt, ...) { (void)v; (void)fmt; DENIED("rb_str_catf"); }
VALUE rb_str_vcatf(VALUE v, const char *fmt, va_list ap) { (void)v; (void)fmt; (void)ap; DENIED("rb_str_vcatf"); }
VALUE rb_class_new_instance_kw(int n, const VALUE *a, VALUE k, int kw) {
    (void)n; (void)a; (void)k; (void)kw; DENIED("rb_class_new_instance_kw");
}
VALUE rb_enc_sprintf(rb_encoding *e,const char *s,...) { (void)e;(void)s;DENIED("rb_enc_sprintf"); }
void rb_enc_raise(rb_encoding *e,VALUE v,const char *s,...) { (void)e;(void)v;(void)s;DENIED("rb_enc_raise"); }
void rb_memerror(void) { DENIED("rb_memerror"); }
void ruby_malloc_size_overflow(size_t c,size_t n) { (void)c;(void)n;DENIED("ruby_malloc_size_overflow"); }
void rb_name_error(ID id,const char *s,...) { (void)id;(void)s;DENIED("rb_name_error"); }
void rb_raise(VALUE v,const char *s,...) { (void)v;(void)s;DENIED("rb_raise"); }
void rb_exc_raise(VALUE v) { (void)v;DENIED("rb_exc_raise"); }
VALUE rb_make_backtrace(void) { DENIED("rb_make_backtrace"); }
VALUE rb_errinfo(void) { DENIED("rb_errinfo"); }
void rb_set_errinfo(VALUE v) { (void)v;DENIED("rb_set_errinfo"); }

/* A recorder refusal aborts Init. Only callbacks that return normally
 * reach the cleanup or supply a result. */
VALUE rb_protect(VALUE (*f)(VALUE), VALUE a, int *s) {
    VALUE result=f(a);
    if (s) *s=0;
    return result;
}
VALUE rb_ensure(VALUE (*f)(VALUE),VALUE a,VALUE (*g)(VALUE),VALUE b) {
    VALUE result=f(a);
    g(b);
    return result;
}
VALUE rb_rescue(VALUE (*f)(VALUE),VALUE a,VALUE (*g)(VALUE,VALUE),VALUE b) {
    (void)g;(void)b;
    return f(a);
}
VALUE rb_rescue2(VALUE (*f)(VALUE),VALUE a,VALUE (*g)(VALUE,VALUE),VALUE b,...) {
    return rb_rescue(f,a,g,b);
}
VALUE rb_exc_new(VALUE v,const char *s,long n) { (void)v;(void)s;(void)n;DENIED("rb_exc_new"); }
VALUE rb_exc_new_cstr(VALUE v,const char *s) { (void)v;(void)s;DENIED("rb_exc_new_cstr"); }
VALUE rb_exc_new_str(VALUE v,VALUE s) { (void)v;(void)s;DENIED("rb_exc_new_str"); }
void rb_jump_tag(int n) { (void)n;DENIED("rb_jump_tag"); }
void rb_sys_fail_str(VALUE msg) { (void)msg;DENIED("rb_sys_fail_str"); }
void rb_timespec_now(struct timespec *ts) { (void)ts;DENIED("rb_timespec_now"); }
VALUE rb_time_new(time_t s, long u) { (void)s;(void)u;DENIED("rb_time_new"); }
VALUE rb_time_nano_new(time_t s, long n) { (void)s;(void)n;DENIED("rb_time_nano_new"); }
VALUE rb_time_timespec_new(const struct timespec *ts, int offset) { (void)ts;(void)offset;DENIED("rb_time_timespec_new"); }
void rb_sys_fail(const char *s) { (void)s;DENIED("rb_sys_fail"); }
VALUE rb_syserr_new(int e,const char *s) { (void)e;(void)s;DENIED("rb_syserr_new"); }
VALUE rb_syserr_new_str(int e,VALUE s) { (void)e;(void)s;DENIED("rb_syserr_new_str"); }
void rb_syserr_fail(int e,const char *s) { (void)e;(void)s;DENIED("rb_syserr_fail"); }
void rb_syserr_fail_str(int e,VALUE s) { (void)e;(void)s;DENIED("rb_syserr_fail_str"); }
void rb_eof_error(void) { DENIED("rb_eof_error"); }
void rb_loaderror(const char *fmt,...) { (void)fmt;DENIED("rb_loaderror"); }
void rb_bug(const char *s,...) { (void)s;DENIED("rb_bug"); }
void rb_fatal(const char *s,...) { (void)s;DENIED("rb_fatal"); }
void rb_gc_adjust_memory_usage(ssize_t n) { (void)n;DENIED("rb_gc_adjust_memory_usage"); }
int rb_during_gc(void) { return 0; }
void rb_gc_mark(VALUE v) { (void)v;DENIED("rb_gc_mark"); }
void rb_gc_mark_locations(const VALUE *a,const VALUE *b) { (void)a;(void)b;DENIED("rb_gc_mark_locations"); }
void rb_check_frozen(VALUE v) { (void)v;DENIED("rb_check_frozen"); }
VALUE rb_io_taint_check(VALUE v) { (void)v;DENIED("rb_io_taint_check"); }
void rb_error_frozen_object(VALUE v) { (void)v;DENIED("rb_error_frozen_object"); }
void rb_error_frozen(const char *what) { (void)what;DENIED("rb_error_frozen"); }
VALUE rb_obj_init_copy(VALUE v,VALUE orig) { (void)v;(void)orig;DENIED("rb_obj_init_copy"); }
void rb_io_check_initialized(rb_io_t *io) { (void)io;DENIED("rb_io_check_initialized"); }
void rb_io_check_closed(rb_io_t *io) { (void)io;DENIED("rb_io_check_closed"); }
void rb_io_set_nonblock(rb_io_t *io) { (void)io;DENIED("rb_io_set_nonblock"); }
VALUE rb_obj_frozen_p(VALUE v) { (void)v;DENIED("rb_obj_frozen_p"); }
const char *rb_obj_classname(VALUE v) { (void)v;DENIED("rb_obj_classname"); }
VALUE rb_obj_is_instance_of(VALUE v,VALUE k) { (void)v;(void)k;DENIED("rb_obj_is_instance_of"); }
VALUE rb_obj_is_proc(VALUE v) { (void)v;DENIED("rb_obj_is_proc"); }
VALUE rb_obj_is_kind_of(VALUE v,VALUE k) { (void)v;(void)k;DENIED("rb_obj_is_kind_of"); }
VALUE rb_class_superclass(VALUE v) { (void)v;DENIED("rb_class_superclass"); }
VALUE rb_mod_ancestors(VALUE v) { (void)v;DENIED("rb_mod_ancestors"); }
VALUE rb_class_inherited_p(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_class_inherited_p"); }
void rb_gc_mark_maybe(VALUE v) { (void)v;DENIED("rb_gc_mark_maybe"); }
void rb_gc_mark_movable(VALUE v) { (void)v;DENIED("rb_gc_mark_movable"); }
VALUE rb_gc_location(VALUE v) { (void)v;DENIED("rb_gc_location"); }

/* Body-only APIs: definitions may reference these, but Init cannot execute
 * them. The runtime archive supplies their real implementations. */
VALUE rb_data_object_wrap(VALUE k,void *p,RUBY_DATA_FUNC m,RUBY_DATA_FUNC f) {
    (void)k;(void)p;(void)m;(void)f;DENIED("Data_Wrap_Struct");
}
VALUE rb_data_object_zalloc(VALUE k,size_t n,RUBY_DATA_FUNC m,RUBY_DATA_FUNC f) {
    (void)k;(void)n;(void)m;(void)f;DENIED("Data_Make_Struct");
}
VALUE rb_data_typed_object_wrap(VALUE k,void *p,const rb_data_type_t *t) { (void)k;(void)p;(void)t;DENIED("TypedData_Wrap_Struct"); }
void *rb_data_typed_object_zalloc(VALUE k,size_t n,const rb_data_type_t *t,VALUE *v) { (void)k;(void)n;(void)t;(void)v;DENIED("TypedData_Make_Struct"); }
int rb_typeddata_is_kind_of(VALUE v,const rb_data_type_t *t) { (void)v;(void)t;DENIED("rb_typeddata_is_kind_of"); }
void *rb_check_typeddata(VALUE v,const rb_data_type_t *t) { (void)v;(void)t;DENIED("TypedData_Get_Struct"); }
void **sp_cext_data_slot(VALUE v) { (void)v;DENIED("DATA_PTR"); }
void *sp_cext_data_ptr(VALUE v) { (void)v;DENIED("DATA_PTR"); }
const rb_data_type_t *sp_cext_data_type(VALUE v) { (void)v;DENIED("RTYPEDDATA_TYPE"); }
static Node *string_node(VALUE v,const char *api) {
    Node *n=node(v,api);
    if (!n->bytes || n->name || n->opaque) refuse(api,"expected string");
    return n;
}
char *sp_cext_string_ptr(VALUE v) {
    Node *n=string_node(v,"RSTRING_PTR");
    if (n->exported) DENIED("RSTRING_PTR");
    n->exposed=1;
    return n->bytes;
}
long sp_cext_string_len(VALUE v) { return (long)string_node(v,"RSTRING_LEN")->length; }
VALUE rb_str_cat(VALUE v,const char *s,long n) { (void)v;(void)s;(void)n;DENIED("rb_str_cat"); }
VALUE rb_str_cat_cstr(VALUE v,const char *s) { (void)v;(void)s;DENIED("rb_str_cat_cstr"); }
VALUE rb_str_concat(VALUE v,VALUE other) { (void)v;(void)other;DENIED("rb_str_concat"); }
VALUE rb_str_resize(VALUE v,long n) { (void)v;(void)n;DENIED("rb_str_resize"); }
VALUE rb_str_times(VALUE s,VALUE n) { (void)s;(void)n;DENIED("rb_str_times"); }
VALUE rb_str_split(VALUE s,const char *sep) { (void)s;(void)sep;DENIED("rb_str_split"); }
VALUE rb_str_locktmp(VALUE v) { (void)v;DENIED("rb_str_locktmp"); }
VALUE rb_str_unlocktmp(VALUE v) { (void)v;DENIED("rb_str_unlocktmp"); }
void rb_str_modify(VALUE v) { (void)v;DENIED("rb_str_modify"); }
void rb_str_modify_expand(VALUE v,long n) { (void)v;(void)n;DENIED("rb_str_modify_expand"); }
void rb_str_set_len(VALUE v,long n) { (void)v;(void)n;DENIED("rb_str_set_len"); }
VALUE rb_str_append(VALUE v,VALUE s) { (void)v;(void)s;DENIED("rb_str_append"); }
VALUE rb_str_buf_append(VALUE v,VALUE s) { (void)v;(void)s;DENIED("rb_str_buf_append"); }
VALUE rb_str_tmp_new(long n) { (void)n;DENIED("rb_str_tmp_new"); }
VALUE rb_str_buf_new(long n) { (void)n;DENIED("rb_str_buf_new"); }
void rb_category_warn(rb_warning_category_t c,const char *s,...) { (void)c;(void)s;DENIED("rb_category_warn"); }
void rb_category_warning(rb_warning_category_t c,const char *s,...) { (void)c;(void)s;DENIED("rb_category_warning"); }
void rb_warn(const char *s,...) { (void)s;DENIED("rb_warn"); }
void rb_warning(const char *s,...) { (void)s;DENIED("rb_warning"); }
VALUE rb_str_to_interned_str(VALUE v) { (void)v;DENIED("rb_str_to_interned_str"); }
VALUE rb_str_new_frozen(VALUE v) { (void)v;DENIED("rb_str_new_frozen"); }
VALUE rb_str_inspect(VALUE str) { (void)str; DENIED("rb_str_inspect"); }
VALUE rb_str_dump(VALUE str) { (void)str; DENIED("rb_str_dump"); }
VALUE rb_str_scrub(VALUE v,VALUE r) { (void)v;(void)r;DENIED("rb_str_scrub"); }
VALUE rb_str_substr(VALUE v,long b,long n) { (void)v;(void)b;(void)n;DENIED("rb_str_substr"); }
long rb_str_strlen(VALUE v) { (void)v;DENIED("rb_str_strlen"); }
VALUE rb_str_length(VALUE v) { (void)v;DENIED("rb_str_length"); }
long rb_str_offset(VALUE v,long pos) { (void)v;(void)pos;DENIED("rb_str_offset"); }
VALUE rb_str_replace(VALUE v,VALUE f) { (void)v;(void)f;DENIED("rb_str_replace"); }
VALUE rb_str_export_locale(VALUE v) { (void)v;DENIED("rb_str_export_locale"); }
VALUE rb_str_encode_ospath(VALUE v) { (void)v;DENIED("rb_str_encode_ospath"); }
VALUE rb_str_export(VALUE v) { (void)v;DENIED("rb_str_export"); }
VALUE rb_str_dup(VALUE v) { (void)v;DENIED("rb_str_dup"); }
VALUE rb_str_new_shared(VALUE v) { (void)v;DENIED("rb_str_new_shared"); }
VALUE rb_str_new_static(const char *s,long n) { return rb_str_new(s,n); }
VALUE rb_str_subseq(VALUE v,long b,long n) { (void)v;(void)b;(void)n;DENIED("rb_str_subseq"); }
int sp_cext_enc_coderange(VALUE v) { (void)v;DENIED("ENC_CODERANGE"); }
VALUE rb_external_str_new(const char *s,long n) { (void)s;(void)n;DENIED("rb_external_str_new"); }
VALUE rb_external_str_new_cstr(const char *s) { (void)s;DENIED("rb_external_str_new_cstr"); }
VALUE rb_locale_str_new(const char *s,long n) { (void)s;(void)n;DENIED("rb_locale_str_new"); }
VALUE rb_locale_str_new_cstr(const char *s) { (void)s;DENIED("rb_locale_str_new_cstr"); }
VALUE rb_filesystem_str_new(const char *s,long n) { (void)s;(void)n;DENIED("rb_filesystem_str_new"); }
VALUE rb_filesystem_str_new_cstr(const char *s) { (void)s;DENIED("rb_filesystem_str_new_cstr"); }
VALUE rb_usascii_str_new(const char *s,long len) { (void)s;(void)len;DENIED("rb_usascii_str_new"); }
VALUE rb_usascii_str_new_cstr(const char *s) { (void)s;DENIED("rb_usascii_str_new_cstr"); }
VALUE rb_enc_str_new(const char *s,long n,rb_encoding *e) { (void)s;(void)n;(void)e;DENIED("rb_enc_str_new"); }
VALUE rb_enc_str_buf_cat(VALUE v,const char *s,long n,rb_encoding *e) { (void)v;(void)s;(void)n;(void)e;DENIED("rb_enc_str_buf_cat"); }
const char *rb_enc_name(rb_encoding *e) { (void)e;DENIED("rb_enc_name"); }
int rb_enc_mbminlen(rb_encoding *e) { (void)e;DENIED("rb_enc_mbminlen"); }
int rb_enc_mbmaxlen(rb_encoding *e) { (void)e;DENIED("rb_enc_mbmaxlen"); }
int rb_enc_mbcput(unsigned int c,void *p,rb_encoding *enc) { (void)c;(void)p;(void)enc;DENIED("rb_enc_mbcput"); }
long rb_enc_strlen(const char *p,const char *e,rb_encoding *enc) { (void)p;(void)e;(void)enc;DENIED("rb_enc_strlen"); }
unsigned int rb_enc_codepoint_len(const char *p,const char *e,int *n,rb_encoding *enc) { (void)p;(void)e;(void)n;(void)enc;DENIED("rb_enc_codepoint_len"); }
VALUE sp_cext_check_convert(VALUE v,int t,const char *n,const char *m,VALUE c) { (void)v;(void)t;(void)n;(void)m;(void)c;DENIED("rb_check_convert_type"); }
VALUE rb_any_to_s(VALUE v) { (void)v;DENIED("rb_any_to_s"); }
VALUE sp_cext_convert_must(VALUE v,int t,const char *n,const char *m,VALUE c) { (void)v;(void)t;(void)n;(void)m;(void)c;DENIED("rb_convert_type"); }
VALUE sp_cext_obj_as_string(VALUE v,VALUE c) { (void)v;(void)c;DENIED("rb_obj_as_string"); }
void rb_notimplement(void) { DENIED("rb_notimplement"); }
int rb_cmpint(VALUE v,VALUE a,VALUE b) { (void)v;(void)a;(void)b;DENIED("rb_cmpint"); }
void rb_cmperr(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_cmperr"); }
void rb_error_arity(int a,int mn,int mx) { (void)a;(void)mn;(void)mx;DENIED("rb_error_arity"); }
VALUE rb_ary_new(void) { DENIED("rb_ary_new"); }
VALUE rb_range_new(VALUE a,VALUE b,int x) { (void)a;(void)b;(void)x;DENIED("rb_range_new"); }
int rb_range_values(VALUE r,VALUE *a,VALUE *b,int *x) { (void)r;(void)a;(void)b;(void)x;DENIED("rb_range_values"); }
VALUE rb_hash(VALUE obj) { (void)obj;DENIED("rb_hash"); }
/* an empty Hash made in Init and handed to Ruby (nokogiri's XSLT @modules):
   an opaque value here, as the bridge's own Init makes it */
VALUE rb_hash_new(void) { Node *n=new_node();n->opaque=T_HASH;return (VALUE)n; }
char *sp_cext_string_cstr(VALUE v) { (void)v;DENIED("StringValueCStr"); }
void ruby_xfree(void *p) { free(p); }
int rb_cloexec_open(const char *p,int f,mode_t m) { (void)p;(void)f;(void)m;DENIED("rb_cloexec_open"); }
int rb_cloexec_dup(int fd) { (void)fd;DENIED("rb_cloexec_dup"); }
int rb_cloexec_fcntl_dupfd(int fd,int n) { (void)fd;(void)n;DENIED("rb_cloexec_fcntl_dupfd"); }
void rb_fd_fix_cloexec(int fd) { (void)fd;DENIED("rb_fd_fix_cloexec"); }
void rb_fd_init(rb_fdset_t *s) { (void)s;DENIED("rb_fd_init"); }
void rb_fd_term(rb_fdset_t *s) { (void)s;DENIED("rb_fd_term"); }
void rb_fd_set(int fd,rb_fdset_t *s) { (void)fd;(void)s;DENIED("rb_fd_set"); }
int rb_fd_isset(int fd,const rb_fdset_t *s) { (void)fd;(void)s;DENIED("rb_fd_isset"); }
int rb_wait_for_single_fd(int fd,int events,struct timeval *tv) { (void)fd;(void)events;(void)tv;DENIED("rb_wait_for_single_fd"); }
int rb_thread_wait_fd(int fd) { (void)fd;DENIED("rb_thread_wait_fd"); }
int rb_thread_fd_writable(int fd) { (void)fd;DENIED("rb_thread_fd_writable"); }
int rb_thread_fd_select(int n,rb_fdset_t *r,rb_fdset_t *w,rb_fdset_t *e,struct timeval *t) { (void)n;(void)r;(void)w;(void)e;(void)t;DENIED("rb_thread_fd_select"); }
void *rb_alloc_tmp_buffer(volatile VALUE *v,long n) { (void)v;(void)n;DENIED("rb_alloc_tmp_buffer"); }
void *rb_alloc_tmp_buffer_with_count(volatile VALUE *v,size_t n,size_t c) { (void)v;(void)n;(void)c;DENIED("rb_alloc_tmp_buffer_with_count"); }
void rb_free_tmp_buffer(volatile VALUE *v) { (void)v;DENIED("rb_free_tmp_buffer"); }
void *sp_cext_allocv(volatile VALUE *v,size_t s,size_t n) { (void)v;(void)s;(void)n;DENIED("RB_ALLOCV_N"); }
rb_encoding *rb_ascii8bit_encoding(void) { DENIED("rb_ascii8bit_encoding"); }
VALUE rb_enc_associate(VALUE v,rb_encoding *e) { (void)v;(void)e;DENIED("rb_enc_associate"); }
int rb_enc_str_asciicompat_p(VALUE v) { (void)v;DENIED("rb_enc_str_asciicompat_p"); }
int rb_enc_str_asciionly_p(VALUE v) { (void)v;DENIED("rb_enc_str_asciionly_p"); }
int rb_enc_str_coderange(VALUE v) { (void)v;DENIED("rb_enc_str_coderange"); }
VALUE rb_hash_new_capa(long n) { (void)n;DENIED("rb_hash_new_capa"); }
VALUE rb_hash_aset(VALUE h,VALUE k,VALUE v) { (void)h;(void)k;(void)v;DENIED("rb_hash_aset"); }
void rb_hash_bulk_insert(long n,const VALUE *v,VALUE h) { (void)n;(void)v;(void)h;DENIED("rb_hash_bulk_insert"); }
VALUE rb_to_int(VALUE v) { (void)v;DENIED("rb_to_int"); }
VALUE rb_check_to_int(VALUE v) { (void)v;DENIED("rb_check_to_int"); }
int rb_num2int(VALUE v) { (void)v;DENIED("NUM2INT"); }
long rb_num2long(VALUE v) { (void)v;DENIED("NUM2LONG"); }
VALUE rb_obj_id(VALUE v) { (void)v;DENIED("rb_obj_id"); }
VALUE rb_obj_class(VALUE v) { (void)v;DENIED("rb_obj_class"); }
VALUE rb_class_name(VALUE v) { (void)v;DENIED("rb_class_name"); }
VALUE rb_class_path(VALUE v) { (void)v;DENIED("rb_class_path"); }
VALUE rb_class_real(VALUE v) { (void)v;DENIED("rb_class_real"); }
const char *rb_class2name(VALUE v) { (void)v;DENIED("rb_class2name"); }
VALUE rb_mod_name(VALUE klass) { (void)klass; DENIED("rb_mod_name"); }
void rb_check_type(VALUE v,int t) { (void)v;(void)t;DENIED("Check_Type"); }
int rb_type(VALUE v) {
    if (FIXNUM_P(v)) return T_FIXNUM;
    if (SYMBOL_P(v)) return T_SYMBOL;
    if (v==Qnil) return T_NIL;
    if (v==Qtrue) return T_TRUE;
    if (v==Qfalse) return T_FALSE;
    Node *n=node(v,"rb_type");
    if (n->bytes) return T_STRING;
    if (!n->name || n->module<0) DENIED("rb_type");
    return n->module ? T_MODULE : T_CLASS;
}
VALUE rb_Integer(VALUE v) { (void)v;DENIED("rb_Integer"); }
VALUE rb_time_num_new(VALUE s,VALUE o) { (void)s;(void)o;DENIED("rb_time_num_new"); }
/* an Integer a Fixnum holds (INT2NUM of an enum in nokogiri's constants): no runtime state */
VALUE rb_ll2inum(long long n) { if(n<RUBY_FIXNUM_MIN || n>RUBY_FIXNUM_MAX)DENIED("LL2NUM");return INT2FIX(n); }
/* Init constructs the Float at runtime, including values JSON cannot represent. */
VALUE rb_float_new(double n) {
    (void)n;
    Node *x=new_node();
    x->opaque=T_FLOAT;
    return (VALUE)x;
}
VALUE rb_ary_new_capa(long n) { (void)n;DENIED("rb_ary_new_capa"); }
VALUE rb_ary_push(VALUE v,VALUE i) { (void)v;(void)i;DENIED("rb_ary_push"); }
VALUE rb_ary_cat(VALUE a,const VALUE *v,long n) { (void)a;(void)v;(void)n;DENIED("rb_ary_cat"); }
VALUE rb_ary_new_from_args(long n,...) { (void)n;DENIED("rb_ary_new_from_args"); }
VALUE rb_ary_new_from_values(long n,const VALUE *v) { (void)n;(void)v;DENIED("rb_ary_new_from_values"); }
VALUE rb_ary_pop(VALUE v) { (void)v;DENIED("rb_ary_pop"); }
VALUE rb_ary_shift(VALUE ary) { (void)ary; DENIED("rb_ary_shift"); }
VALUE rb_ary_unshift(VALUE ary, VALUE item) { (void)ary; (void)item; DENIED("rb_ary_unshift"); }
VALUE rb_ary_clear(VALUE ary) { (void)ary; DENIED("rb_ary_clear"); }
VALUE rb_ary_reverse(VALUE v) { (void)v; DENIED("rb_ary_reverse"); }
VALUE rb_ary_sort(VALUE v) { (void)v; DENIED("rb_ary_sort"); }
VALUE rb_ary_sort_bang(VALUE v) { (void)v; DENIED("rb_ary_sort_bang"); }
void rb_ary_store(VALUE v,long i,VALUE item) { (void)v;(void)i;(void)item;DENIED("rb_ary_store"); }
VALUE rb_ary_resize(VALUE ary, long size) { (void)ary; (void)size; DENIED("rb_ary_resize"); }
VALUE rb_ary_delete_at(VALUE ary, long index) { (void)ary; (void)index; DENIED("rb_ary_delete_at"); }
VALUE rb_ary_aref(int n,const VALUE *args,VALUE v) { (void)n;(void)args;(void)v;DENIED("rb_ary_aref"); }
VALUE rb_ary_entry(VALUE v,long i) { (void)v;(void)i;DENIED("rb_ary_entry"); }
long sp_cext_array_len(VALUE v) { (void)v;DENIED("RARRAY_LEN"); }
const VALUE *rb_array_const_ptr(VALUE v) { (void)v;DENIED("RARRAY_CONST_PTR"); }
VALUE rb_ary_subseq(VALUE v,long b,long n) { (void)v;(void)b;(void)n;DENIED("rb_ary_subseq"); }
VALUE rb_ary_dup(VALUE ary) { (void)ary; DENIED("rb_ary_dup"); }
VALUE rb_ary_freeze(VALUE ary) { (void)ary; DENIED("rb_ary_freeze"); }
VALUE rb_assoc_new(VALUE key, VALUE value) { (void)key; (void)value; DENIED("rb_assoc_new"); }
VALUE rb_ary_plus(VALUE a, VALUE b) { (void)a; (void)b; DENIED("rb_ary_plus"); }
VALUE rb_ary_concat(VALUE a, VALUE b) { (void)a; (void)b; DENIED("rb_ary_concat"); }
VALUE rb_ary_replace(VALUE a, VALUE b) { (void)a; (void)b; DENIED("rb_ary_replace"); }
VALUE rb_hash_aref(VALUE h,VALUE k) { (void)h;(void)k;DENIED("rb_hash_aref"); }
VALUE rb_hash_lookup(VALUE h,VALUE k) { (void)h;(void)k;DENIED("rb_hash_lookup"); }
int rb_get_kwargs(VALUE h,const ID *ids,int req,int opt,VALUE *out) {
    (void)h;(void)ids;(void)req;(void)opt;(void)out;DENIED("rb_get_kwargs");
}
VALUE rb_hash_lookup2(VALUE h,VALUE k,VALUE d) { (void)h;(void)k;(void)d;DENIED("rb_hash_lookup2"); }
VALUE rb_hash_fetch(VALUE hash, VALUE key) { (void)hash; (void)key; DENIED("rb_hash_fetch"); }
VALUE rb_hash_delete(VALUE hash, VALUE key) { (void)hash; (void)key; DENIED("rb_hash_delete"); }
VALUE rb_hash_dup(VALUE h) { (void)h;DENIED("rb_hash_dup"); }
VALUE rb_hash_set_ifnone(VALUE hash, VALUE value) { (void)hash; (void)value; DENIED("rb_hash_set_ifnone"); }
VALUE rb_extract_keywords(VALUE *hash) { (void)hash;DENIED("rb_extract_keywords"); }
VALUE rb_hash_clear(VALUE h) { (void)h;DENIED("rb_hash_clear"); }
VALUE rb_hash_freeze(VALUE h) { (void)h;DENIED("rb_hash_freeze"); }
VALUE rb_hash_update_by(VALUE h,VALUE other,rb_hash_update_func *f) { (void)h;(void)other;(void)f;DENIED("rb_hash_update_by"); }
void rb_hash_foreach(VALUE h,int (*f)(VALUE,VALUE,VALUE),VALUE a) { (void)h;(void)f;(void)a;DENIED("rb_hash_foreach"); }
size_t sp_cext_hash_size(VALUE h) { (void)h;DENIED("RHASH_SIZE"); }
size_t rb_hash_size_num(VALUE h) { (void)h;DENIED("rb_hash_size_num"); }
VALUE rb_hash_size(VALUE h) { (void)h;DENIED("rb_hash_size"); }

void rb_check_arity(int n,int min,int max) { (void)n;(void)min;(void)max;DENIED("rb_check_arity"); }
void rb_need_block(void) { DENIED("rb_need_block"); }
ID rb_frame_this_func(void) { DENIED("rb_frame_this_func"); }
int rb_block_given_p(void) { DENIED("rb_block_given_p"); }
VALUE rb_block_proc(void) { DENIED("rb_block_proc"); }
VALUE rb_yield_splat(VALUE v) { (void)v;DENIED("rb_yield_splat"); }
VALUE rb_yield_block(VALUE v,VALUE d,int n,const VALUE *a,VALUE b) { (void)v;(void)d;(void)n;(void)a;(void)b;DENIED("rb_yield_block"); }
VALUE rb_each(VALUE v) { (void)v;DENIED("rb_each"); }
VALUE rb_yield(VALUE v) { (void)v;DENIED("rb_yield"); }
VALUE rb_yield_values(int n,...) { (void)n;DENIED("rb_yield_values"); }
VALUE rb_yield_values2(int n,const VALUE *v) { (void)n;(void)v;DENIED("rb_yield_values2"); }
void rb_gc(void) { DENIED("rb_gc"); }
void rb_gc_start(void) { DENIED("rb_gc_start"); }

ID rb_intern2(const char *s, long len) {
    if (len < 0 || memchr(s, 0, (size_t)len)) refuse("rb_intern2", "invalid literal length");
    char *name = malloc((size_t)len + 1);
    if (!name) refuse("rb_intern2", "out of memory");
    memcpy(name, s, (size_t)len); name[len] = 0;
    ID id = rb_intern(name); free(name); return id;
}
VALUE rb_check_funcall(VALUE v, ID id, int argc, const VALUE *args) {
    (void)v; (void)id; (void)argc; (void)args;
    DENIED("rb_check_funcall");
}
VALUE rb_funcallv(VALUE v, ID id, int argc, const VALUE *args) {
    if (v == rb_cClass && argc <= 1 && !strcmp(required_id_name(id), "new")) return rb_class_new(argc ? args[0] : rb_cObject);
    DENIED("rb_funcallv");
}
VALUE rb_funcall_passing_block(VALUE v, ID id, int argc, const VALUE *args) { (void)v; (void)id; (void)argc; (void)args; DENIED("rb_funcall_passing_block"); }
VALUE rb_io_path(VALUE io) { (void)io; DENIED("rb_io_path"); }
VALUE rb_io_print(int n,const VALUE *a,VALUE io) { (void)n;(void)a;(void)io;DENIED("rb_io_print"); }
VALUE rb_iv_get(VALUE v, const char *s) { (void)v;(void)s;DENIED("rb_iv_get"); }
VALUE rb_iv_set(VALUE v, const char *s, VALUE a) {
    Node *n=owner(v,"rb_iv_set");
    if (n->module<0 || !s || s[0]!='@') DENIED("rb_iv_set");
    return a;
}
VALUE rb_obj_instance_variables(VALUE v) { (void)v;DENIED("rb_obj_instance_variables"); }
VALUE rb_ivar_get(VALUE v, ID id) { (void)v;(void)id;DENIED("rb_ivar_get"); }
VALUE rb_ivar_set(VALUE v, ID id, VALUE a) { return rb_iv_set(v,rb_id2name(id),a); }
VALUE rb_ivar_defined(VALUE v, ID id) { (void)v;(void)id;DENIED("rb_ivar_defined"); }

VALUE rb_proc_new(rb_block_call_func_t f,VALUE d) { (void)f;(void)d;DENIED("rb_proc_new"); }
VALUE rb_block_call(VALUE v, ID id, int n, const VALUE *a, rb_block_call_func_t f, VALUE d) { (void)v;(void)id;(void)n;(void)a;(void)f;(void)d;DENIED("rb_block_call"); }
void rb_set_end_proc(void (*fn)(VALUE),VALUE data) { (void)fn;(void)data; }
VALUE rb_catch_obj(VALUE t,rb_block_call_func_t f,VALUE d) { (void)t;(void)f;(void)d;DENIED("rb_catch_obj"); }
void rb_throw_obj(VALUE t,VALUE v) { (void)t;(void)v;DENIED("rb_throw_obj"); }
VALUE rb_catch(const char *t,rb_block_call_func_t f,VALUE d) { (void)t;(void)f;(void)d;DENIED("rb_catch"); }
void rb_throw(const char *t,VALUE v) { (void)t;(void)v;DENIED("rb_throw"); }
void rb_iter_break(void) { DENIED("rb_iter_break"); }
void rb_iter_break_value(VALUE v) { (void)v;DENIED("rb_iter_break_value"); }

ID sp_cext_scanned_sym2id(VALUE v) { return (ID)(v >> RUBY_SPECIAL_SHIFT); }
VALUE rb_to_symbol(VALUE v) { (void)v;DENIED("rb_to_symbol"); }
VALUE rb_str_intern(VALUE v) { (void)v;DENIED("rb_str_intern"); }
long long rb_num2ll(VALUE v) { (void)v;DENIED("NUM2LL"); }
unsigned long rb_num2ulong(VALUE v) { (void)v;DENIED("NUM2ULONG"); }
unsigned int rb_num2uint(VALUE v) { (void)v;DENIED("NUM2UINT"); }
short rb_num2short(VALUE v) { (void)v;DENIED("NUM2SHORT"); }
unsigned short rb_num2ushort(VALUE v) { (void)v;DENIED("NUM2USHORT"); }
char rb_num2chr(VALUE v) { (void)v;DENIED("NUM2CHR"); }
unsigned long long rb_num2ull(VALUE v) { (void)v;DENIED("NUM2ULL"); }
int sp_cext_integer_sign(VALUE v) { (void)v;DENIED("RBIGNUM_POSITIVE_P"); }
size_t rb_absint_numwords(VALUE v,size_t n,size_t *z) { (void)v;(void)n;(void)z;DENIED("rb_absint_numwords"); }
size_t rb_absint_size(VALUE v,int *z) { (void)v;(void)z;DENIED("rb_absint_size"); }
long long rb_big2ll(VALUE v) { (void)v;DENIED("rb_big2ll"); }
unsigned long long rb_big2ull(VALUE v) { (void)v;DENIED("rb_big2ull"); }
VALUE rb_int2big(intptr_t n) { (void)n;DENIED("rb_int2big"); }
VALUE rb_uint2big(uintptr_t n) { (void)n;DENIED("rb_uint2big"); }
VALUE rb_big_norm(VALUE v) { (void)v;DENIED("rb_big_norm"); }
VALUE rb_dbl2big(double d) { (void)d;DENIED("rb_dbl2big"); }
VALUE rb_big2str(VALUE v,int base) { (void)v;(void)base;DENIED("rb_big2str"); }
VALUE rb_ull2inum(unsigned long long n) { if(n>(unsigned long long)RUBY_FIXNUM_MAX)DENIED("ULL2NUM");return INT2FIX((long long)n); }
VALUE rb_int2inum(intptr_t n) { (void)n; DENIED("rb_int2inum"); }
VALUE rb_uint2inum(uintptr_t n) { (void)n; DENIED("rb_uint2inum"); }
VALUE rb_Rational(VALUE a, VALUE b) { (void)a; (void)b; DENIED("rb_Rational"); }
VALUE rb_complex_new(VALUE a, VALUE b) { (void)a; (void)b; DENIED("rb_complex_new"); }
struct timespec rb_time_timespec(VALUE v) { (void)v;DENIED("rb_time_timespec"); }
struct timespec rb_time_timespec_interval(VALUE v) { (void)v;DENIED("rb_time_timespec_interval"); }
struct timeval rb_time_timeval(VALUE v) { (void)v;DENIED("rb_time_timeval"); }
struct timeval rb_time_interval(VALUE v) { (void)v;DENIED("rb_time_interval"); }
VALUE rb_Float(VALUE v) { (void)v;DENIED("rb_Float"); }
double rb_big2dbl(VALUE v) { (void)v;DENIED("rb_big2dbl"); }
double rb_float_value(VALUE v) { (void)v;DENIED("rb_float_value"); }
double rb_cstr_to_dbl(const char *s, int mode) { (void)s;(void)mode;DENIED("rb_cstr_to_dbl"); }
double rb_str_to_dbl(VALUE v, int mode) { (void)v;(void)mode;DENIED("rb_str_to_dbl"); }
double rb_num2dbl(VALUE v) { (void)v;DENIED("NUM2DBL"); }
VALUE rb_rational_num(VALUE v) { (void)v;DENIED("rb_rational_num"); }
VALUE rb_rational_den(VALUE v) { (void)v;DENIED("rb_rational_den"); }
VALUE rb_complex_real(VALUE v) { (void)v;DENIED("rb_complex_real"); }
VALUE rb_complex_imag(VALUE v) { (void)v;DENIED("rb_complex_imag"); }
VALUE rb_str_to_inum(VALUE s,int b,int check) { (void)s;(void)b;(void)check;DENIED("rb_str_to_inum"); }
VALUE rb_cstr_to_inum(const char *s,int b,int check) { (void)s;(void)b;(void)check;DENIED("rb_cstr_to_inum"); }
VALUE rb_cstr2inum(const char *s,int b) { (void)s;(void)b;DENIED("rb_cstr2inum"); }
VALUE rb_integer_unpack(const void *words,size_t n,size_t size,size_t nails,int flags) {
    (void)words;(void)n;(void)size;(void)nails;(void)flags;DENIED("rb_integer_unpack");
}
int rb_integer_pack(VALUE v,void *w,size_t n,size_t s,size_t nails,int flags) { (void)v;(void)w;(void)n;(void)s;(void)nails;(void)flags;DENIED("rb_integer_pack"); }
VALUE rb_obj_dup(VALUE v) { (void)v;DENIED("rb_obj_dup"); }
VALUE rb_obj_clone(VALUE v) { (void)v;DENIED("rb_obj_clone"); }
VALUE rb_obj_freeze(VALUE v) { (void)v;DENIED("rb_obj_freeze"); }
VALUE rb_path2class(const char *path) {
    VALUE v=rb_cObject;
    char *names=copy(path);
    for (char *at=names; at; ) {
        char *next=strstr(at,"::");
        if (next) *next=0;
        v=rb_const_get(v,rb_intern(at));
        at=next ? next+2 : NULL;
    }
    free(names);
    owner(v,"rb_path2class");
    return v;
}
VALUE rb_ary_each(VALUE v) { (void)v;DENIED("rb_ary_each"); }
VALUE rb_ary_includes(VALUE v,VALUE i) { (void)v;(void)i;DENIED("rb_ary_includes"); }
VALUE rb_path_to_class(VALUE path) { (void)path;DENIED("rb_path_to_class"); }
VALUE rb_ary_delete(VALUE v,VALUE i) { (void)v;(void)i;DENIED("rb_ary_delete"); }
VALUE sp_cext_obj_write(VALUE o,VALUE *s,VALUE v) { (void)o;(void)s;(void)v;DENIED("RB_OBJ_WRITE"); }
void sp_cext_obj_written(VALUE o,VALUE v) { (void)o;(void)v;DENIED("RB_OBJ_WRITTEN"); }
ID rb_sym2id(VALUE v) { (void)v;DENIED("rb_sym2id"); }
VALUE rb_id2sym(ID id) { (void)id;DENIED("rb_id2sym"); }
VALUE rb_id2str(ID id) { (void)id;DENIED("rb_id2str"); }
VALUE rb_sym_to_s(VALUE v) { (void)v;DENIED("rb_sym_to_s"); }
VALUE rb_sym2str(VALUE v) { (void)v;DENIED("rb_sym2str"); }
VALUE rb_str_plus(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_str_plus"); }
int rb_str_cmp(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_str_cmp"); }
VALUE rb_str_equal(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_str_equal"); }
int rb_proc_arity(VALUE v) { (void)v;DENIED("rb_proc_arity"); }
VALUE rb_str_to_str(VALUE v) { (void)v;DENIED("rb_str_to_str"); }
VALUE rb_String(VALUE v) { (void)v;DENIED("rb_String"); }
VALUE sp_cext_to_str(VALUE v,VALUE c) { (void)v;(void)c;DENIED("StringValue"); }
int rb_scan_args(int argc,const VALUE *argv,const char *fmt,...) { (void)argc;(void)argv;(void)fmt;DENIED("rb_scan_args"); }
void *ruby_xmalloc(size_t n) { return alloc(n); }
static size_t allocation_size(size_t c,size_t n) {
    if(n && c>SIZE_MAX/n)refuse("allocation","integer overflow");
    return c*n;
}
void *ruby_xmalloc2(size_t c,size_t n) { return alloc(allocation_size(c,n)); }
double ruby_strtod(const char *s, char **end) { (void)s;(void)end;DENIED("ruby_strtod"); }
char *ruby_strdup(const char *s) { size_t n=strlen(s)+1; char *copy=alloc(n); memcpy(copy,s,n); return copy; }
void *ruby_xcalloc(size_t c,size_t n) { return alloc(allocation_size(c,n)); }
void *ruby_xrealloc(void *p,size_t n) { void *q=realloc(p,n); if(!q)refuse("xrealloc","out of memory"); return q; }
void *ruby_xrealloc2(void *p,size_t c,size_t n) { return ruby_xrealloc(p,allocation_size(c,n)); }
int rb_enc_get_index(VALUE v) { (void)v;DENIED("rb_enc_get_index"); }
/* a constant of the build, as the bridge answers it */
int rb_utf8_encindex(void) { return 1; }
int rb_usascii_encindex(void) { return 2; }
rb_encoding *rb_enc_find(const char *n) { (void)n;DENIED("rb_enc_find"); }
int rb_enc_find_index(const char *n) { (void)n;DENIED("rb_enc_find_index"); }
/* A UTF-8 String made in Init (nokogiri's version constants come through
   rb_external_str_new_with_enc): the encoding is a marker here, as the
   bridge's own Init makes the value; any other encoding refuses. */
static char utf8_marker;
rb_encoding *rb_utf8_encoding(void) { return (rb_encoding *)(void *)&utf8_marker; }
VALUE rb_external_str_new_with_enc(const char *s,long n,rb_encoding *e) {
    if(e!=rb_utf8_encoding())refuse("rb_external_str_new_with_enc","only UTF-8 Strings are recorded during Init");
    return rb_str_new(s,n);
}
VALUE rb_enc_str_new_cstr(const char *s,rb_encoding *e) { (void)s;(void)e;DENIED("rb_enc_str_new_cstr"); }
rb_encoding *rb_to_encoding(VALUE v) { (void)v;DENIED("rb_to_encoding"); }
VALUE rb_range_beg_len(VALUE r,long *b,long *l,long n,int e) { (void)r;(void)b;(void)l;(void)n;(void)e;DENIED("rb_range_beg_len"); }
VALUE rb_call_super(int n,const VALUE *v) { (void)n;(void)v;DENIED("rb_call_super"); }
rb_encoding *rb_usascii_encoding(void) { DENIED("rb_usascii_encoding"); }
rb_encoding *rb_enc_from_index(int i) { (void)i;DENIED("rb_enc_from_index"); }
int rb_enc_to_index(rb_encoding *e) { (void)e;DENIED("rb_enc_to_index"); }
rb_encoding *rb_enc_compatible(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_enc_compatible"); }
rb_encoding *rb_enc_check(VALUE a,VALUE b) { (void)a;(void)b;DENIED("rb_enc_check"); }
rb_encoding *rb_enc_get(VALUE v) { (void)v;DENIED("rb_enc_get"); }
VALUE rb_obj_encoding(VALUE v) { (void)v;DENIED("rb_obj_encoding"); }
VALUE rb_enc_from_encoding(rb_encoding *e) { (void)e;DENIED("rb_enc_from_encoding"); }
VALUE rb_enc_associate_index(VALUE v,int i) { (void)v;(void)i;DENIED("rb_enc_associate_index"); }
VALUE rb_str_conv_enc(VALUE v,rb_encoding *from,rb_encoding *to) { (void)v;(void)from;(void)to;DENIED("rb_str_conv_enc"); }
VALUE rb_str_export_to_enc(VALUE v,rb_encoding *e) { (void)v;(void)e;DENIED("rb_str_export_to_enc"); }
VALUE rb_str_encode(VALUE v,VALUE to,int f,VALUE o) { (void)v;(void)to;(void)f;(void)o;DENIED("rb_str_encode"); }
VALUE rb_enc_default_internal(void) { DENIED("rb_enc_default_internal"); }
VALUE rb_enc_default_external(void) { DENIED("rb_enc_default_external"); }
rb_encoding *rb_default_external_encoding(void) { DENIED("rb_default_external_encoding"); }
rb_encoding *rb_locale_encoding(void) { DENIED("rb_locale_encoding"); }
rb_encoding *rb_filesystem_encoding(void) { DENIED("rb_filesystem_encoding"); }
rb_encoding *rb_default_internal_encoding(void) { DENIED("rb_default_internal_encoding"); }
VALUE rb_enc_interned_str_cstr(const char *s,rb_encoding *e) { (void)s;(void)e;DENIED("rb_enc_interned_str_cstr"); }
VALUE rb_enc_interned_str(const char *s,long n,rb_encoding *e) { (void)s;(void)n;(void)e;DENIED("rb_enc_interned_str"); }
/* a constant of the build, as the bridge answers it */
int rb_ascii8bit_encindex(void) { return 0; }

void *rb_thread_call_with_gvl(void *(*fn)(void *), void *data) {
    (void)fn; (void)data;
    DENIED("rb_thread_call_with_gvl");
}
void *rb_nogvl(void *(*fn)(void *), void *data, void (*ubf)(void *), void *ubf_data, int flags) {
    (void)fn; (void)data; (void)ubf; (void)ubf_data; (void)flags;
    DENIED("rb_nogvl");
}
void *rb_thread_call_without_gvl(void *(*fn)(void *), void *data,
                               void (*ubf)(void *), void *ubf_data) {
    (void)fn; (void)data; (void)ubf; (void)ubf_data;
    DENIED("rb_thread_call_without_gvl");
}
