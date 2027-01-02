/* Declaration and literal-dispatch API shared by the build-time recorder
 * and the opted-in compiler bridge. */
#ifndef SPINEL_RECORD_H
#define SPINEL_RECORD_H
#ifndef ANYARGS
#ifdef __cplusplus
#define ANYARGS ...
#else
#define ANYARGS
#endif
#endif
#define RUBY_METHOD_FUNC(f) ((VALUE (*)(ANYARGS))(f))
#define RB_NO_KEYWORDS 0
#define RB_PASS_KEYWORDS 1
VALUE rb_class_new_instance_kw(int, const VALUE *, VALUE, int);
#define SP_CEXT_BUILTINS(X) \
    X(rb_mKernel, "Kernel", 1) \
    X(rb_cBasicObject, "BasicObject", 0) \
    X(rb_cObject, "Object", 0) \
    X(rb_cClass, "Class", 0) \
    X(rb_cModule, "Module", 0) \
    X(rb_cString, "String", 0) \
    X(rb_cArray, "Array", 0) \
    X(rb_cHash, "Hash", 0) \
    X(rb_cInteger, "Integer", 0) \
    X(rb_cFloat, "Float", 0) \
    X(rb_cIO, "IO", 0) \
    X(rb_cSymbol, "Symbol", 0) \
    X(rb_cNumeric, "Numeric", 0) \
    X(rb_cTime, "Time", 0) \
    X(rb_cFile, "File", 0) \
    X(rb_cDir, "Dir", 0) \
    X(rb_cRandom, "Random", 0) \
    X(rb_cRegexp, "Regexp", 0) \
    X(rb_cRange, "Range", 0) \
    X(rb_cProc, "Proc", 0) \
    X(rb_cStruct, "Struct", 0) \
    X(rb_cThread, "Thread", 0) \
    X(rb_cEncoding, "Encoding", 0)
#define SP_CEXT_DECLARE(var, name, module) extern VALUE var;
SP_CEXT_BUILTINS(SP_CEXT_DECLARE)
#undef SP_CEXT_DECLARE
VALUE rb_define_class(const char *, VALUE);
VALUE rb_obj_alloc(VALUE);
VALUE rb_define_class_under(VALUE, const char *, VALUE);
VALUE rb_define_module(const char *);
VALUE rb_define_module_under(VALUE, const char *);
void rb_define_method(VALUE, const char *, VALUE (*)(ANYARGS), int);
void rb_define_protected_method(VALUE, const char *, VALUE (*)(ANYARGS), int);
void rb_define_private_method(VALUE, const char *, VALUE (*)(ANYARGS), int);
void rb_define_singleton_method(VALUE, const char *, VALUE (*)(ANYARGS), int);
void rb_define_module_function(VALUE, const char *, VALUE (*)(ANYARGS), int);
#define rb_define_global_const(name, value) rb_define_const(rb_cObject, (name), (value))
#define rb_define_global_function(name, fn, arity) rb_define_module_function(rb_mKernel, (name), (fn), (arity))

#if defined(__cplusplus) && __cplusplus >= 201103L
/* In C++ a typed method or captureless lambda needs a cast to VALUE (*)(...). */
extern "C++" {
template <typename... Args>
static inline VALUE (*sp_cext_method(VALUE (*f)(Args...)))(...) {
    return reinterpret_cast<VALUE (*)(...)>(reinterpret_cast<void (*)(void)>(f));
}
#define SP_CEXT_METHOD_OVERLOAD(name)                                               \
    template <typename F> static inline auto name(VALUE owner, const char *method,  \
                                                  F f, int arity)                   \
        -> decltype((void)sp_cext_method(+f)) {                                    \
        name(owner, method, sp_cext_method(+f), arity);                             \
    }
SP_CEXT_METHOD_OVERLOAD(rb_define_method)
SP_CEXT_METHOD_OVERLOAD(rb_define_private_method)
SP_CEXT_METHOD_OVERLOAD(rb_define_singleton_method)
SP_CEXT_METHOD_OVERLOAD(rb_define_module_function)
#undef SP_CEXT_METHOD_OVERLOAD
}
#endif

void rb_define_alloc_func(VALUE, VALUE (*)(VALUE));
void rb_define_const(VALUE, const char *, VALUE);
void rb_const_set(VALUE, ID, VALUE);
void rb_define_alias(VALUE, const char *, const char *);
void rb_define_attr(VALUE, const char *, int, int);
void rb_prepend_module(VALUE, VALUE);
void rb_include_module(VALUE, VALUE);
void rb_extend_object(VALUE, VALUE);
void rb_undef_method(VALUE, const char *);
void rb_undef_alloc_func(VALUE);
ID rb_intern(const char *);
ID rb_intern2(const char *, long);
#define rb_intern_const rb_intern
#define RUBY_CONST_ID(var, str) ((var) = rb_intern(str))
#define RUBY_CONST_ID_CACHE(result, str) do { result rb_intern(str); } while (0)
#define CONST_ID RUBY_CONST_ID
#define CONST_ID_CACHE RUBY_CONST_ID_CACHE
const char *rb_id2name(ID);
static inline VALUE rb_define_class_id_under(VALUE outer, ID id, VALUE superclass) {
    return rb_define_class_under(outer, rb_id2name(id), superclass ? superclass : rb_cObject);
}
static inline VALUE rb_define_module_id_under(VALUE outer, ID id) {
    return rb_define_module_under(outer, rb_id2name(id));
}
int rb_is_const_id(ID);
int rb_is_global_id(ID);
int rb_is_instance_id(ID);
int rb_is_class_id(ID);
int rb_is_local_id(ID);
int rb_is_attrset_id(ID);
VALUE rb_str_new(const char *, long);
VALUE rb_str_new_cstr(const char *);
#define rb_str_new2 rb_str_new_cstr
VALUE rb_str_freeze(VALUE);
VALUE rb_str_intern(VALUE);
VALUE rb_to_symbol(VALUE);
#define rb_to_id(v) SYM2ID(rb_to_symbol(v))
#define rb_intern_str(v) SYM2ID(rb_str_intern(v))
VALUE rb_funcall(VALUE, ID, int, ...);
VALUE rb_check_funcall(VALUE, ID, int, const VALUE *);
VALUE rb_funcallv(VALUE, ID, int, const VALUE *);
#define rb_funcall2 rb_funcallv
/* rb_funcallv with the running C method's block */
VALUE rb_funcall_passing_block(VALUE, ID, int, const VALUE *);
/* a send whose argument count is the Array's, known only when it runs */
VALUE rb_apply(VALUE, ID, VALUE);
#define rb_proc_call(proc, args) rb_apply((proc), rb_intern("call"), (args))
#define rb_struct_size(s) rb_funcall((s), rb_intern("size"), 0)
#define rb_struct_members(s) rb_funcall((s), rb_intern("members"), 0)
#define rb_struct_s_members(k) rb_funcall((k), rb_intern("members"), 0)
#define rb_struct_aref(s, key) rb_funcall((s), rb_intern("[]"), 1, (key))
#define rb_struct_aset(s, key, v) rb_funcall((s), rb_intern("[]="), 2, (key), (v))
#define rb_struct_getmember(s, id) rb_struct_aref((s), ID2SYM(id))
/* initialize, sent as CRuby's rb_obj_call_init sends it: with the C
   method's block (nokogiri's Node.new { ... }), its value dropped */
#define rb_obj_call_init(obj, argc, argv) ((void)rb_funcall_passing_block((obj), rb_intern("initialize"), (argc), (argv)))
/* Thread.current and its fiber-local values */
#define rb_thread_current() rb_funcall(rb_cThread, rb_intern("current"), 0)
#define rb_thread_local_aref(thread, id) rb_funcall((thread), rb_intern("[]"), 1, ID2SYM(id))
#define rb_thread_local_aset(thread, id, value) rb_funcall((thread), rb_intern("[]="), 2, ID2SYM(id), (value))
/* Class.new during Init: a class with no constant of its own */
VALUE rb_class_new(VALUE);
static inline VALUE rb_define_class_id(ID id, VALUE super) {
    (void)id;   /* CRuby creates an anonymous class */
    return rb_class_new(super ? super : rb_cObject);
}
#define rb_class_new_instance(argc, argv, klass) rb_funcallv((klass), rb_intern("new"), (argc), (argv))
/* StringValue: a String as it is, anything else through its to_str */
VALUE sp_cext_to_str(VALUE, VALUE);
#define StringValue(v) ((v) = (RB_TYPE_P((v), T_STRING) ? (v) : \
  sp_cext_to_str((v), rb_respond_to((v), rb_intern("to_str")) ? rb_funcall((v), rb_intern("to_str"), 0) : Qundef)))
#define RB_BLOCK_CALL_FUNC_ARGLIST(yielded, data) VALUE yielded, VALUE data, int argc, const VALUE *argv, VALUE blockarg
typedef VALUE rb_block_call_func(RB_BLOCK_CALL_FUNC_ARGLIST(yielded_arg, callback_arg));
typedef rb_block_call_func *rb_block_call_func_t;
VALUE rb_proc_new(rb_block_call_func_t, VALUE);
void rb_set_end_proc(void (*)(VALUE), VALUE);
VALUE rb_block_call(VALUE, ID, int, const VALUE *, rb_block_call_func_t, VALUE);
VALUE rb_obj_instance_variables(VALUE);
VALUE rb_iv_get(VALUE, const char *);
VALUE rb_iv_set(VALUE, const char *, VALUE);
VALUE rb_ivar_get(VALUE, ID);
#define rb_attr_get rb_ivar_get
VALUE rb_ivar_set(VALUE, ID, VALUE);
VALUE rb_ivar_defined(VALUE, ID);
VALUE rb_const_get(VALUE, ID);
VALUE rb_const_get_at(VALUE, ID);
int rb_const_defined(VALUE, ID);
int rb_const_defined_at(VALUE, ID);
VALUE rb_eval_string(const char *);
/* The recorder collects the literal global reads for the compiler. */
#define rb_stdin rb_eval_string("$stdin")
#define rb_stdout rb_eval_string("$stdout")
#define rb_stderr rb_eval_string("$stderr")
VALUE rb_catch_obj(VALUE, rb_block_call_func_t, VALUE);
void rb_throw_obj(VALUE, VALUE) SP_CEXT_NORETURN;
VALUE rb_eval_string_protect(const char *, int *);
VALUE rb_catch(const char *, rb_block_call_func_t, VALUE);
void rb_throw(const char *, VALUE) SP_CEXT_NORETURN;
void rb_iter_break(void) SP_CEXT_NORETURN;
void rb_iter_break_value(VALUE) SP_CEXT_NORETURN;

/* CRuby answers these by calling the Ruby method, so they are rb_funcall with
 * a literal name: the scanner records the name, and an override answers as it
 * does in CRuby. The same object is equal without a call, as in CRuby. */
#define rb_equal(a, b) ({ VALUE sp_eq_a_ = (a), sp_eq_b_ = (b); \
  sp_eq_a_ == sp_eq_b_ || RTEST(rb_funcall(sp_eq_a_, rb_intern("=="), 1, sp_eq_b_)) ? Qtrue : Qfalse; })
#define rb_eql(a, b) ({ VALUE sp_eql_a_ = (a), sp_eql_b_ = (b); \
  sp_eql_a_ == sp_eql_b_ || RTEST(rb_funcall(sp_eql_a_, rb_intern("eql?"), 1, sp_eql_b_)); })
#define rb_obj_method(obj, name) rb_funcall((obj), rb_intern("method"), 1, (name))
#define rb_respond_to(obj, id) RTEST(rb_funcall((obj), rb_intern("respond_to?"), 1, ID2SYM(id)))
/* rb_check_convert_type: the value as it is when it is the type, else what the
 * named conversion answers, nil when it does not respond; the method is the
 * call site's literal, so the scanner records it as it does StringValue's */
VALUE sp_cext_check_convert(VALUE, int, const char *, const char *, VALUE);
#define rb_check_convert_type(v, t, tname, method) ({ VALUE sp_cc_v_ = (v); int sp_cc_t_ = (t); \
  rb_type(sp_cc_v_) == sp_cc_t_ && sp_cc_t_ != T_DATA ? sp_cc_v_ : sp_cext_check_convert(sp_cc_v_, sp_cc_t_, (tname), (method), \
    rb_obj_respond_to(sp_cc_v_, rb_intern(method), 1) ? rb_funcall(sp_cc_v_, rb_intern(method), 0) : Qnil); })
#define rb_check_array_type(v) rb_check_convert_type((v), T_ARRAY, "Array", "to_ary")
#define rb_check_hash_type(v) rb_check_convert_type((v), T_HASH, "Hash", "to_hash")
VALUE sp_cext_convert_must(VALUE, int, const char *, const char *, VALUE);
#define rb_convert_type(v, t, tname, method) ({ VALUE sp_cm_v_ = (v); int sp_cm_t_ = (t); \
  rb_type(sp_cm_v_) == sp_cm_t_ && sp_cm_t_ != T_DATA ? sp_cm_v_ : sp_cext_convert_must(sp_cm_v_, sp_cm_t_, (tname), (method), \
    rb_obj_respond_to(sp_cm_v_, rb_intern(method), 1) ? rb_funcall(sp_cm_v_, rb_intern(method), 0) : Qundef); })
#define rb_check_string_type(v) rb_check_convert_type((v), T_STRING, "String", "to_str")
/* ex as in CRuby: 1 or 4 leaves out private methods, and 2 with either of
   them protected ones */
#define rb_method_boundp(klass, id, ex) ({ \
  VALUE sp_mb_klass_ = (klass); VALUE sp_mb_name_ = ID2SYM(id); int sp_mb_ex_ = (ex); \
  int sp_mb_public_ = sp_mb_ex_ & 5; \
  RTEST(sp_mb_public_ && (sp_mb_ex_ & 2) \
        ? rb_funcall(sp_mb_klass_, rb_intern("public_method_defined?"), 1, sp_mb_name_) \
        : rb_funcall(sp_mb_klass_, rb_intern("method_defined?"), 1, sp_mb_name_)) || \
  (!sp_mb_public_ && RTEST(rb_funcall(sp_mb_klass_, rb_intern("private_method_defined?"), 1, sp_mb_name_))); })
#define rb_ary_to_ary(v) ({ VALUE sp_aa_v_ = (v); \
  VALUE sp_aa_a_ = rb_check_convert_type(sp_aa_v_, T_ARRAY, "Array", "to_ary"); \
  NIL_P(sp_aa_a_) ? rb_ary_new_from_args(1, sp_aa_v_) : sp_aa_a_; })
#define rb_obj_respond_to(obj, id, priv) \
  RTEST(rb_funcall((obj), rb_intern("respond_to?"), 2, ID2SYM(id), (priv) ? Qtrue : Qfalse))
VALUE rb_any_to_s(VALUE);
VALUE rb_str_to_str(VALUE);
VALUE rb_String(VALUE);
/* rb_obj_as_string is a macro, not a bridge function, so the scanner sees its to_s as a literal name */
VALUE sp_cext_obj_as_string(VALUE, VALUE);
#define rb_obj_as_string(v) ({ VALUE sp_os_v_ = (v); \
  rb_type(sp_os_v_) == T_STRING ? sp_os_v_ : sp_cext_obj_as_string(sp_os_v_, rb_funcall(sp_os_v_, rb_intern("to_s"), 0)); })
#define rb_inspect(v) rb_obj_as_string(rb_funcall((v), rb_intern("inspect"), 0))
#endif
