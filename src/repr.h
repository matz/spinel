/* repr.h -- a value's C representation, read off the analysis.

   The type of a node or a local says what Ruby value it holds; how that
   value is laid out in C is decided by a handful of flags the analysis sets
   beside the type: a shared-mutable String read as its handle, a nilable
   Integer holding its nil beside the value, a value-type object held by
   value, a read narrowed past a nil guard. repr_of gathers those flags into
   one answer, so the boxers and the readers can ask one question instead of
   each consulting the flags they know about. */
#ifndef SPINEL_REPR_H
#define SPINEL_REPR_H

#include "compiler.h"

typedef enum {
  RK_NONE,      /* no value: unknown or void */
  RK_SCALAR,    /* an immediate: Integer, Float, true/false, Symbol, nil */
  RK_OPT,       /* an Integer or Float that can hold nil beside its value: an
                   sp_oint / sp_ofloat, or an ivar with a byte in iv__nilb */
  RK_STRUCT,    /* a by-value builtin struct: Range, Time, Complex, Rational,
                   Process::Tms, a Class */
  RK_VOBJ,      /* a user object of a value-type class, held by value */
  RK_PTR,       /* a heap pointer, NULL for nil */
  RK_BOXED      /* an sp_RbVal */
} ReprKind;

typedef struct Repr {
  TyKind ty;              /* the node's or slot's type as inferred */
  TyKind as_ty;           /* the type it is stored as (comp_ntype for a node:
                             the handle under a strbuf mark or demand) */
  TyKind narrowed;        /* a read narrowed past a nil guard: its non-nil
                             type, or TY_UNKNOWN */
  TyKind elem;            /* an Array: the type its C container holds each
                             element as (an IntArray's Integer, a PolyArray's
                             box, an object array's class); else TY_UNKNOWN */
  TyKind key, val;        /* a Hash: the types its C table holds the keys
                             and the values as (a StrPolyHash's String and
                             box); else TY_UNKNOWN */
  TyKind range;           /* a Range: the type its C struct holds its bounds
                             as (an sp_Range's Integer, a Float end kept
                             beside them; an sp_FloatRange's Float; an
                             sp_StrRange's String); else TY_UNKNOWN */
  unsigned char kind;     /* ReprKind */
  unsigned may_nil:1;     /* the value can be nil in this representation:
                             an Integer or Float that holds its nil (an
                             oint, a nil byte); a user object, Symbol,
                             String, Array, Hash or IO the nil fact
                             (analyze_nil.c, #7444) says may be; any other
                             pointer whose NULL is its nil */
  unsigned handle:1;      /* a slot that holds the shared String handle */
  unsigned dyn_cls:1;     /* an object of a class with subclasses: its box
                             reads the class id from the object */
  unsigned exc:1;         /* held as an sp_Exception, or as a user exception
                             subclass's struct, whose leading members mirror
                             sp_Exception's: the layout a (sp_Exception *)
                             cast reads. Which class the value is stays the
                             type's: as_ty is TY_EXCEPTION for the builtin
                             and an object type for a subclass */
  unsigned opt_producer:1; /* a scalar producer returns its optional form;
                              a narrowed leaf can still have RK_OPT from
                              its slot without returning that form */
  unsigned big:1;         /* an Integer held as an sp_Bigint * */
  unsigned untyped:1;     /* meaningful only with RK_NONE: no type was
                             inferred (TY_UNKNOWN, or no node or slot at
                             all), as against a value-less void. A flag
                             beside the kind, not a kind of its own, so no
                             switch on the kind changes */
  unsigned char cell;     /* ReprCell: where a local's value lives, for the
                             slot and for a read of it */
  unsigned char strbuf_src; /* ReprStrSrc: where a shared String's box comes
                               from */
} Repr;

/* Where a shared-mutable String's boxed form comes from. */
typedef enum {
  RS_NONE,
  RS_HANDLE,     /* a variable's own handle: a local, an ivar, an ivar
                    write; or a static slot holding the handle */
  RS_SLOT_POLY   /* a narrowed read of a String slot that settled poly */
} ReprStrSrc;

/* Where a local's value lives. */
typedef enum {
  RC_NONE,       /* its own C variable, lv_<name> */
  RC_HEAP        /* is_cell: a heap cell an escaping proc shares with the
                    scope, read and written through *_cell_<name> */
} ReprCell;

/* Whether r carries a shared String handle representation (slot handle or
   non-boxed handle source). */
static inline int repr_is_strbuf(Repr r) {
  return r.kind == RK_PTR && (r.handle || r.strbuf_src != RS_NONE);
}
/* Typed storage keeps a String handle. Expression results can still be
   byte views, so this rule only applies to the destination slot. */
static inline int repr_storage_is_handle(TyKind t) { return t == TY_STRING; }
/* Does a call's settled return route hand back a shared String handle? */
int repr_native_call_handle(Compiler *c, int node);
int repr_direct_box_handle(Compiler *c, int v);
int repr_call_returns_handle(Compiler *c, int v);
/* Can recv (inner after stripping single parentheses) supply a computed
   String receiver? nil_tested is the caller's existing guard. */
int repr_string_receiver_expr(Compiler *c, int recv, int inner, int nil_tested, int *nonnil);
int repr_string_iterator_handle(Compiler *c, int node);
/* The handle entry of a zero-argument native String reader. */
const char *repr_native_string_symbol(const NativeMethod *m);
const NativeMethod *repr_native_string_reader(Compiler *c, int node);
int scope_always_raises(Compiler *c, int mi);
const NativeMethod *repr_super_native_keeps(Compiler *c, int n); /* super into a native keeps binding (#9258) */
/* The native binding whose handle a boxed call's arm for class k publishes. */
const NativeMethod *repr_native_arm_handle(Compiler *c, int v, int k);
/* A builtin receiver conversion's String operand, or -1. */
int repr_string_conversion_operand(Compiler *c, int v);
/* A boxed to_s that keeps its String receiver beside fresh user returns. */
int repr_boxed_to_s_operand(Compiler *c, int v);
/* A boxed call whose reader arms all hold shared String handles. */
int repr_boxed_reader_handle(Compiler *c, int v);
/* A reflected ivar whose box can supply a String mutator's receiver. */
int repr_boxed_ivar_mutation(Compiler *c, int n);
/* The representation of node `node`'s value. */
Repr repr_of(const Compiler *c, int node);
/* repr_of(c, node).as_ty alone: the type the value is stored as, without
   the rest of the Repr (the nil-scalar form, whose query on a poly receiver
   walks every class it may hold) */
TyKind repr_as_ty(const Compiler *c, int node);
/* Whether an Integer or Float Array expression can hold a nil element at run
   time through any alias of it (NIE_MARKED or NIE_REACH). */
int repr_elem_nil_reach(const Compiler *c, int node);
/* Can the Array in an ivar slot contain nil, including through an alias?
   Covers both numeric and pointer elements. */
int repr_ivar_elem_nil_reach(const Compiler *c, int cid, int iv);
/* Is the node an Integer Range held by value (an sp_Range)? */
int repr_range_value(const Compiler *c, int v);
/* Is the node a Class held by value (an sp_Class)? */
int repr_class_value(const Compiler *c, int v);
/* Is the node a typed Proc value (not boxed)? */
int repr_proc_value(const Compiler *c, int v);
int repr_self_handle(const Compiler *c, int scope);
/* Self is an object whose leading payload is the embedded String handle. */
int repr_self_string_object(const Compiler *c, int scope);
int repr_self_boxed(const Compiler *c, int scope);
int repr_self_shared(const Compiler *c, int node);
/* The representation of a local variable's slot (a global's and a
   constant's LocalVar too). */
Repr repr_of_slot(const Compiler *c, const LocalVar *lv);
/* Physical form of an already-rendered, non-optional value with no
   backing node. Prefer the actual holder, result or parameter when known. */
Repr repr_rendered(const Compiler *c, TyKind type, int handle);
/* Can the closure cell of local lv hold its value, and so ride a capture struct (a proc's, or a define_method block's
   environment)? A Float capture is a real sp_float field, not the proc's argument slot; a by-value struct rides its
   own cell (#3995 for the class; the Range / Rational / Complex siblings were left on the reject, and Time / Tms / a
   String range after them). */
int repr_cell_capturable(const Compiler *c, const LocalVar *lv);
/* An Array operand's stored representation. A subclass keeps its node's
   Array projection rather than its object's local-slot representation. */
Repr repr_array_operand(Compiler *c, int node);

/* One physical append after dispatch. The operation may grow the Array
   and raise on a frozen receiver. Keep receiver and payload alive through
   the store. A Ruby send returns that same receiver. */
typedef enum {
  AP_BOX,        /* heterogeneous Array: store an sp_RbVal */
  AP_HOLD,       /* scalar or String handle */
  AP_OPTIONAL,   /* numeric payload with a nil bit */
  AP_CHECK,      /* check a box against the element kind, preserving nil */
  AP_UNRESOLVED  /* legacy raise/void token */
} ArrayPushInput;
typedef struct {
  TyKind array;
  TyKind element;
  ArrayPushInput input;
} ArrayPushPlan;
ArrayPushPlan repr_array_push(TyKind array, Repr value);
/* Native storage without a specific holder, e.g. a synthesized field. */
static inline Repr repr_storage(const Compiler *c, TyKind type) {
  return repr_rendered(c, type, repr_storage_is_handle(type));
}
/* The representation of class cid's ivar slot iv, of its class variable
   slot idx, and of method scope sc's value. */
Repr repr_of_ivar(const Compiler *c, int cid, int iv);
Repr repr_of_cvar(const Compiler *c, int cid, int idx);
TyKind repr_poly_result_slot(TyKind result);
/* A materialized result. An inlined call can inherit optional storage
   from its callee even when the call node alone does not produce it. */
Repr repr_result_slot(Compiler *c, int id, TyKind ret, int handle, const Scope *callee);
/* The joined result of a dispatch. Pass -1 when the slot does not
   belong to the call node (e.g. a delegated operator). */
Repr repr_dispatch_slot(Compiler *c, int id, TyKind ret, int handle);
TyKind repr_method_ret_ty(const Scope *sc);
int repr_method_ret_is_handle(const Scope *sc);
Repr repr_of_ret(const Compiler *c, const Scope *sc);
int method_is_void(const Scope *s);
struct CplanClassSwitch;
/* Common result of an obj.class.m switch, including the optional
   numeric ABI required when any same-typed arm returns a nil bit. */
TyKind repr_class_switch_ret(Compiler *c, const struct CplanClassSwitch *p, int *oint);

int method_ret_is_oint(const Scope *s);
int scope_takes_self_by_value(const Compiler *c, const Scope *s);

/* Settled C-ABI representation of a method's `self` parameter (and of a
   class's instance receiver in a dispatch arm). One source of truth read by
   method signatures, prologues, poly dispatch arms, self-boxing helpers,
   proc self-captures, and bound-method trampolines. */
typedef enum {
  SA_SELF_NONE = 0,  /* top-level def, or class method without _sp_cls */
  SA_SELF_CLS,       /* class method taking `sp_Class _sp_cls` */
  SA_SELF_BOXED,     /* `sp_RbVal self` (Object/Numeric/Array/Hash/boxed Range) */
  SA_SELF_STRBUF,    /* `sp_String *self` (String reopen handle) */
  SA_SELF_STR_BYTES, /* `const char *self` (raw-bytes String reopen) */
  SA_SELF_INT,       /* `sp_int self` */
  SA_SELF_FLOAT,     /* `double self` */
  SA_SELF_SYM,       /* `sp_int self` (Symbol) */
  SA_SELF_NIL,       /* `int self` (NilClass) */
  SA_SELF_BOOL,      /* `int self` (TrueClass / FalseClass) */
  SA_SELF_RANGE,     /* `sp_Range self` (by-value Range) */
  SA_SELF_TIME,      /* `sp_Time *self` */
  SA_SELF_REGEX,     /* `mrb_regexp_pattern *self` */
  SA_SELF_THREAD,    /* `sp_thread *self` */
  SA_SELF_FIBER,     /* `sp_Fiber *self` */
  SA_SELF_RANDOM,    /* `sp_Random *self` (class c_name is u_Random) */
  SA_SELF_EXC,       /* `sp_Exception *self` */
  SA_SELF_IO,        /* `sp_File *self` */
  SA_SELF_CLASS,     /* `sp_Class self` */
  SA_SELF_VOBJ,      /* `sp_<cn> self` (by-value user class, non-initialize) */
  SA_SELF_PTR        /* `sp_<cn> *self` (ordinary user class pointer) */
} ScopeSelfKind;

/* Pure AST/scope parameter-shape summary (safe to query during analysis
   as well as codegen; never touches codegen-only memos). */
typedef struct {
  int nreq;                  /* required leading positional parameters */
  int nopt;                  /* optional (defaulted) positional parameters */
  int npost;                 /* required trailing (post-rest) positional parameters */
  int nkw;                   /* declared keyword parameters */
  unsigned has_rest:1;       /* signature declares `*rest` (or anonymous `*`) */
  unsigned has_kwrest:1;     /* signature declares `**kwrest` (or `**nil` / `...`) */
  unsigned plain_positional:1; /* plain required positional params only */
} ScopeParams;

typedef struct {
  ScopeSelfKind self_kind;
  const char *self_deref;    /* "." for SA_SELF_VOBJ, "->" for other instance methods, NULL when !takes_self */
  Repr ret;                  /* Ruby result and settled C return representation */
  ScopeParams params;        /* settled parameter-shape summary */
  unsigned takes_self:1;     /* instance method taking `self` parameter */
  unsigned takes_self_cls:1; /* class method taking `sp_Class _sp_cls` */
  unsigned has_blk_param:1;  /* escaping `&blk` passed as `sp_Proc *const` */
  unsigned ret_void:1;       /* C function returns `void` */
} ScopeAbi;

/* Pure parameter-shape summary for method scope `si` (analysis- and codegen-safe). */
ScopeParams repr_scope_params(const Compiler *c, int si);

/* Classify the C representation of `self` for instance method `mi` (or -1)
   when invoked on receiver class `cls_id`. */
ScopeSelfKind repr_self_kind_for(const Compiler *c, int cls_id, int mi);
/* Settled C-ABI contract for method scope `si` (0 <= si < c->nscopes). */
ScopeAbi repr_scope_abi(Compiler *c, int si);
/* Attribute/native-assignment handle queries and ivar node slot lookup (repr.c). */
int user_assign_handle(Compiler *c, int id);
const NativeMethod *native_assign_keeps(Compiler *c, int id);
int ivar_node_slot(Compiler *c, int node, int *cid, int *iv);
/* repr_of_slot(c, lv).kind alone, without the rest (dyn_cls scans the
   classes): what inference asks of a global's or constant's slot on every
   read. */
/* A block parameter seen at the element type of one iteration arm. */
ReprKind repr_slot_kind_as(const Compiler *c, const LocalVar *lv, TyKind type);
ReprKind repr_slot_kind(const Compiler *c, const LocalVar *lv);
/* Is r a Hash that holds its keys as `key` and its values as `val`? */
int repr_hash_is(Repr r, TyKind key, TyKind val);
/* Called once the analysis is final (the end of analyze_program): from here
   on the flags repr_of reads no longer change. */
void repr_seal(Compiler *c);
/* The scalar kind of an sp_oint / sp_ofloat value, or TY_UNKNOWN when
   its representation has no nil beside a scalar. */
TyKind repr_opt_kind(const Compiler *c, int node);
/* Whether node has an sp_oint / sp_ofloat form of its own (including a nil literal). */
int repr_has_opt(const Compiler *c, int node);
/* A scalar slot whose nil must be tested separately from its value:
   the numeric optional forms or a Symbol with the nil id. */
int repr_has_nil_sentinel(const Compiler *c, int node, TyKind t);
/* Whether node's own C expression produces an sp_oint / sp_ofloat directly
   (including a nil literal, reading Repr.opt_producer). */
int repr_opt_producer(const Compiler *c, int node);
/* Whether an Integer or Float node's box has to read its nil (emit_boxed's
   sp_box_oint / sp_box_ofloat): the node has an sp_oint form of its own. */
int repr_nil_scalar(const Compiler *c, int node, TyKind t);
/* Does a user object of kind t box with the class id it carries
   (sp_box_nullable_obj_dyn)? Its class has a subclass, and it is neither a
   value type nor an exception, whose object starts with its class name. */
int repr_dyn_cls(const Compiler *c, TyKind t);
/* the flag readers that decide it (old names: box_nullable_arg, the local
   arm of call_returns_nullable_int) */
int repr_box_nullable_arg(Compiler *c, int v);
/* Receiver type for method dispatch, coercing untyped empty literals
   (`[].m` -> poly array, `{}.m` -> str-keyed poly hash). */
TyKind comp_recv_type(Compiler *c, int recv);
/* Is v a String-element read/removal on a String Array or String-valued Hash
   that answers the container's handle directly? */
int one_str_elem_call(Compiler *c, int v, TyKind rt);
/* Can this element handle be read like a variable slot? */
int repr_string_element_slot(Compiler *c, int v);
int nil_method_result_fits(Scope *s, Repr want);

/* R1 (--repr-check): the form a boxer gave a value, recorded at each of
   emit_boxed's and emit_boxed_text's returns, and the form repr_of predicts
   for it. */
typedef enum {
  RF_PASS,          /* already an sp_RbVal */
  RF_NIL_EFFECT,    /* evaluated for its effect, then nil */
  RF_INT,           /* sp_box_int */
  RF_INT_NIL,       /* an Integer boxed with its nil: sp_box_oint */
  RF_FLT,           /* sp_box_float */
  RF_FLT_NIL,       /* a Float boxed with its nil: sp_box_ofloat */
  RF_BIGINT,        /* a Bignum, NULL as nil */
  RF_STR,           /* String handle box */
  RF_BOOL,
  RF_SYM,
  RF_STRUCT,        /* a by-value struct: a Range, Time, Complex, Rational,
                       Process::Tms, Class */
  RF_NULLABLE,      /* a pointer, NULL as nil, with its static class id */
  RF_NULLABLE_DYN,  /* a pointer whose class id is read from the object */
  RF_VOBJ,          /* a value-type object, boxed by copy */
  RF_STRBUF_HANDLE, /* the shared String's existing handle */
  RF_PTR_ARRAY,     /* a nested table or object array, stamped */
  RF_YIELD,         /* a yield lowered to a proc call answering boxed */
  RF_SPECIAL,       /* a shape-specific box: a splat, an empty literal,
                       Hash.new, a Regexp, a refusal */
  RF__COUNT
} ReprForm;

/* the form a value of representation r is boxed in */
ReprForm repr_box_form(const Compiler *c, Repr r);
/* Can node's box (emit_boxed) hold a heap pointer, which a temp holding
   the box across an allocation has to root? */
int repr_box_holds_heap(Compiler *c, int node);
/* Does boxing a value of representation r build a new heap object (a by-value
   struct's cell, a value object's copy, a String handle made around bytes,
   which is what boxing a String's bytes does)?
   A box that only tags a pointer, a scalar or a handle that exists does not,
   and so holds nothing the value's own root does not. A form this cannot
   tell answers yes. */
int repr_box_allocates(const Compiler *c, Repr r);
const char *repr_form_name(int form);
/* --repr-check is on */
extern int g_repr_check;
/* --repr-check: ask repr_of of a node codegen is about to emit, whose
   answer is dropped; the C must not change (repr_of changes nothing) */
void repr_check_ask(const Compiler *c, int node);
/* --dump-repr is on (#7501) */
extern int g_dump_repr;
/* --dump-repr: each slot's representation, one sorted line per slot, as
   the final analysis gives it (malloc'd text) */
char *repr_dump(const Compiler *c);

/* ---- Stores (R6) ----
   The C value class of a kind, what C allows between two of them: a store
   of one class into a slot of another converts, or does not fit. */
enum { SC_NONE, SC_ARITH, SC_PTR, SC_STRUCT, SC_BOXED };
int repr_store_class(const Compiler *c, TyKind t);
/* Does a value of kind `from`, written as it is, keep its value in a slot
   of kind `to` (store_fits)? */
int repr_store_fits(Compiler *c, TyKind from, TyKind to);

/* The form emit_coerce stores a value into a typed slot in. */
typedef enum {
  CF_FIT,           /* written as it is */
  CF_BOX,           /* boxed into a poly slot */
  CF_EMPTY_LIT,     /* an empty [] / {} / Array.new / Hash.new built at the slot's kind */
  CF_NIL_SENT,      /* the slot's nil (sp_oint_nil(), NULL, a boxed nil): a nil
                       literal, or a value with no C type evaluated for its
                       effect */
  CF_INT2BIG,       /* an Integer widened into a Bignum slot */
  CF_EXC_UP,        /* a program exception subclass pointer upcast to sp_Exception * */
  CF_POLY_RHS,      /* a boxed value through its scalar conversion
                       (emit_poly_rhs_coerced) */
  CF_CHECKED_UNBOX, /* a boxed value through the checked unbox */
  CF_STRBUF_HANDLE, /* a String into a shared String handle
                       slot, as the handle it is or a fresh one
                       (emit_strbuf_ivar_store) */
  CF_STR_BYTES,     /* borrow the bytes of an existing String handle */
  CF_HASH_WIDEN,    /* a fresh narrower Hash widened into a poly-valued or general Hash slot */
  CF_ARRAY_WIDEN,   /* a fresh typed Array widened into a general Array slot */
  CF_CONVERT,       /* a conversion Ruby makes itself: truthiness, a Bignum
                       or Rational to a Float */
  CF_REFUSE,        /* no conversion keeps the value: refused */
  CF__COUNT
} CoerceForm;
/* How emit_coerce may convert: hold as-is, or run a Ruby conversion. */
enum { CO_HOLD, CO_CONVERT };
/* the form emit_coerce stores `node` into a `slot` slot in (how: CO_HOLD
   or CO_CONVERT) */
int repr_values_fit(Compiler *c, Repr source, Repr dest);
int repr_coerce_form(Compiler *c, int node, TyKind slot, int how);
/* the same, with the kind of the value as stored (store_value_kind) through
   from_out: emit_coerce's plan */
int repr_coerce_plan(Compiler *c, int node, TyKind slot, int how, TyKind *from_out);
int repr_plan_store(Compiler *c, int node, Repr dest, int how, TyKind *from_out);
/* the form emit_coerce_text stores an already-rendered `from` value in */
int repr_coerce_text_form(Compiler *c, int node, TyKind from, TyKind slot, int how);
int repr_text_conversion(Compiler *c, int node, Repr source, Repr dest, int how);
const char *repr_coerce_form_name(int form);
/* Runtime helper converting a fresh primitive typed Array (TY_INT_ARRAY /
   TY_FLOAT_ARRAY / TY_STR_ARRAY) to sp_PolyArray *, or NULL for other kinds. */
const char *repr_array_widen_fn(TyKind from);
/* Did the analysis mark `node`, a fresh typed Array of kind `t`
   (`TY_INT_ARRAY` / `TY_FLOAT_ARRAY` / `TY_STR_ARRAY`), as one its holder
   keeps widened to the general `PolyArray` (`box_lift_arr`)? */
int repr_array_box_lift(const Compiler *c, int node, TyKind t);
/* Did the analysis mark `node`, a new typed Hash of kind `t`, as one its
   box keeps as the general Hash (`box_lift_arr`, sp_PolyPolyHash_lift)? */
int repr_hash_box_lift(const Compiler *c, int node, TyKind t);
/* Runtime conversion helper from a typed Array (`Int`/`Float`/`Str`) to a
   general `PolyArray` (NULL for other kinds). When `str_handles` is nonzero,
   `TY_STR_ARRAY` uses `sp_StrArray_to_poly_handles`; otherwise
   `sp_StrArray_to_poly_fmt`. */
const char *repr_array_to_poly_fn(TyKind t, int str_handles);
/* "Int" / "Str" / "Float" for the sp_<K>Array_* runtime family, or NULL. */
const char *array_kind(TyKind t);
/* "Poly" or array_kind(t) for sp_<K>Array_* operations (NULL for Ptr/non-Array). */
const char *repr_array_cname(TyKind t);
/* "Poly" / "Ptr" / array_kind(t) for loops and storage-family dispatch. */
const char *array_iter_kind(TyKind t);
/* Does sp_<k>Array have new_cap(n)? */
int array_has_new_cap(const char *k);
/* The class id sp_raise_frozen_array_at names for Array kind rt, or NULL. */
const char *array_frozen_cls(TyKind rt);
/* Inverse of array_kind: "Int"/"Float"/"Str" -> TY_*_ARRAY, or TY_UNKNOWN. */
TyKind array_kind_ty(const char *k);
/* Element/value kind, store entry suffix, and held kind for typed containers. */
TyKind typed_elem_kind(TyKind rt);
const char *typed_elem_sfx(TyKind rt);
const char *typed_elem_store_sfx(TyKind rt);
TyKind typed_elem_held(TyKind rt);
static inline int typed_elem_is_handle(TyKind rt) {
  const TyTraits *tr = ty_traits_of(rt);
  return tr && tr->elem_sfx && tr->elem_sfx[0] != '\0';
}

/* Can this local hold a String, directly or through a container, box or
   native binding? Check repr_of_slot(...).handle for the slot ABI. */
int repr_local_may_hold_string(const Compiler *c, const LocalVar *lv);
/* Does this global, constant or class variable access use a String handle?
   For a constant on a class value every possible holder must agree. */
int repr_static_share(const Compiler *c, int node);
/* Does this assignment store into a String handle slot? This includes
   attributes backed by fields. In value position the assignment then
   supplies the handle just like a read of that slot (RS_HANDLE). */
int repr_write_share(const Compiler *c, int node);
/* a read such a slot can be: a global's, a constant's (bare or `A::B`), a
   class variable's */
int repr_static_read_kind(NodeKind k);
/* a read of a variable's slot: an instance variable's, or a static one above */
int repr_slot_read_kind(NodeKind k);
/* a read of any variable: a local's, or a slot's */
int repr_var_read_kind(NodeKind k);

/* Is node n the frozen String literal itself (a literal of a file whose
   literals are frozen, or a freeze, -@ or dedup of one)? Its handle is the
   literal's own static object, never a new one. */
int repr_frozen_literal(Compiler *c, int n);
int repr_frozen_literal_ascii(Compiler *c, int n);
/* ...with nothing run besides it: no statements before it in parentheses */
int repr_frozen_literal_alone(Compiler *c, int n);
/* A literal that can supply static bytes without executing a call. */
int repr_static_string_literal(Compiler *c, int n);
/* True for a builtin nonblocking read with an output buffer argument. */
int io_read_nonblock_outbuf(Compiler *c, int id);
/* Nonblocking / native IO fill call answering its supplied String buffer (or a
   new String when nil): output buffer argument position, or -1. */
int strbuf_io_outbuf(Compiler *c, int id);

int implicit_self_reader_cid(Compiler *c, int id);
int sn_guard_pending(Compiler *c, int id);
TyKind yield_site_type(Compiler *c, int node);
TyKind store_value_kind(Compiler *c, int node);

#endif
