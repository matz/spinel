/* codegen_call_ffi.c -- callback arguments and their C trampolines. */
#define SP_CODEGEN_ALLOW_UNSUPPORTED
#include "codegen_internal.h"
#include "codegen_call_arms.h"

/* Emit a compile-time trampoline that lets a compiled Ruby method be passed as
   an ffi_callback C function pointer. It takes the C-ABI args the callback
   declares, converts each to the target method's inferred parameter type
   (boxing a poly param, casting a scalar one), calls the compiled method, and
   converts the result to the callback's return type. In a program that declares
   a blocking call the callback may come from inside one, so the trampoline brings
   the worker back into the world around all of that, and out again before C sees
   the result. The definition is appended to g_procs; returns the trampoline's
   unique name. */
static int ffi_declares_blocking(Compiler *c) {
  for (int i = 0; i < c->n_ffi_funcs; i++)
    if (c->ffi_funcs[i].blocking) return 1;
  return 0;
}

static const char *emit_ffi_cb_trampoline(Compiler *c, int cbidx, int mi) {
  FfiCallback *k = &c->ffi_callbacks[cbidx];
  Scope *ts = &c->scopes[mi];
  const char *tid = uid_new();
  Buf *pb = &g_pbuf.procs;
  int bracket = ffi_declares_blocking(c);
  buf_printf(pb, "static %s __sp_ffi_cb_%s(", ffi_c_type(k->ret_spec), tid);
  for (int i = 0; i < k->nargs; i++) {
    if (i) buf_puts(pb, ", ");
    buf_printf(pb, "%s _a%d", ffi_cb_arg_ctype(k->arg_specs[i]), i);
  }
  if (k->nargs == 0) buf_puts(pb, "void");
  buf_puts(pb, ") {\n  ");
  if (bracket) buf_puts(pb, "int _nd = sp_native_callback_enter();\n  ");
  /* sp_<target>(converted args) */
  Buf call; memset(&call, 0, sizeof call);
  buf_puts(&call, mc_method(c, ts));
  buf_puts(&call, "(");
  for (int i = 0; i < k->nargs; i++) {
    if (i) buf_puts(&call, ", ");
    const char *spec = k->arg_specs[i];
    TyKind p = TY_UNKNOWN;
    int p_h = 0;
    if (i < ts->nparams && ts->pnames[i]) {
      LocalVar *lv = scope_local(ts, ts->pnames[i]);
      if (lv) { Repr lr = repr_of_slot(c, lv); p = lr.as_ty; p_h = lr.handle; }
    }
    char a[16]; snprintf(a, sizeof a, "_a%d", i);
    /* A :str argument is C's bytes, with none of the marks a String's bytes
       carry before them: the String the method gets is a copy of them (as
       an ffi_func's :str answer is), and NULL is nil. The copy, and the
       handle or box made of it, allocate: each is rooted before the next
       argument's copy, ahead of the call, or a collection that copy runs
       frees the one before it. */
    if (ffi_spec_is_str(spec)) {
      if (p == TY_STRING || p == TY_POLY || p == TY_UNKNOWN) {
        buf_printf(pb, "const char *_s%d = sp_str_dup_external(%s); SP_GC_ROOT(_s%d);\n  ", i, a, i);
        if (p == TY_STRING && !p_h) { buf_printf(&call, "_s%d", i); continue; }
        if (p_h) buf_printf(pb, "sp_String *_f%d = sp_strface_h_bytes(_s%d); SP_GC_ROOT(_f%d);\n  ", i, i, i);
        else buf_printf(pb, "sp_RbVal _f%d = sp_box_str_new(_s%d); SP_GC_ROOT_RBVAL(_f%d);\n  ", i, i, i);
        buf_printf(&call, "_f%d", i);
        continue;
      }
    }
    switch (p) {
    case TY_POLY: case TY_UNKNOWN:           /* param is sp_RbVal: box it */
      if (sp_streq(spec, "ptr"))                          buf_printf(&call, "sp_box_foreign_ptr((void *)%s)", a);
      else if (sp_streq(spec, "float") || sp_streq(spec, "double")) buf_printf(&call, "sp_box_float(%s)", a);
      else                                                buf_printf(&call, "sp_box_int((sp_int)%s)", a);
      break;
    case TY_INT:    buf_printf(&call, sp_streq(spec, "ptr") ? "(sp_int)(uintptr_t)%s" : "(sp_int)%s", a); break;
    case TY_STRING: buf_printf(&call, "(const char *)%s", a); break;
    case TY_FLOAT:  buf_printf(&call, "(sp_float)%s", a); break;
    default:        buf_printf(&call, "(sp_int)%s", a); break;
    }
  }
  buf_puts(&call, ")");
  const char *out = bracket ? "sp_native_callback_leave(_nd); " : "";
  /* convert the result to the callback's return type */
  if (sp_streq(k->ret_spec, "void")) {
    buf_printf(pb, "%s;\n%s}\n", call.p ? call.p : "", bracket ? "  sp_native_callback_leave(_nd);\n" : "");
  }
  else {
    const char *rc = ffi_c_type(k->ret_spec);
    TyKind rt = method_is_void(ts) ? TY_NIL : repr_method_ret_ty(ts);
    int rt_h = !method_is_void(ts) && repr_method_ret_is_handle(ts);
    /* A C integer or double return takes no nil: the ffi gem's NUM2INT /
       NUM2DBL raise TypeError for it, where the trampoline handed C the 0
       under a boxed nil's tag, or the slot's nil as a number. */
    int dbl = sp_streq(k->ret_spec, "float") || sp_streq(k->ret_spec, "double");
    int string = ffi_spec_is_str(k->ret_spec);
    int num = !string && !sp_streq(k->ret_spec, "ptr") && !sp_streq(k->ret_spec, "bool");
    Buf val; memset(&val, 0, sizeof val);   /* the value C gets */
    if (string) {
      if (rt == TY_NIL) buf_printf(&val, "(%s, (const char *)NULL)", call.p);
      else if (rt_h || (ty_is_object(rt) && comp_ary_is_str(c, ty_object_class(rt))))
        buf_printf(&val, "sp_strbuf_read((sp_String *)%s)", call.p);
      else {
        buf_puts(&val, "({ sp_RbVal v = ");
        emit_boxed_ret_call(c, ts, call.p, &val);
        buf_puts(&val, "; sp_poly_nil_p(v) ? NULL : sp_poly_arg_str_chk(v); })");
      }
      if (sp_streq(k->ret_spec, "binstr")) {
        buf_printf(pb, "const char *s = %s; size_t len = s ? sp_str_byte_len(s) : 0; "
                       "if (len > INT_MAX) sp_raise_cls(\"RangeError\", \"binary callback result too large\"); "
                       "sp_ffi_bin_len = (int)len; %sreturn s;\n}\n", val.p, out);
        free(val.p); val.p = NULL;
      }
    }
    else if (ty_is_untyped(rt)) {
      if (sp_streq(k->ret_spec, "ptr"))                             buf_printf(&val, "(%s)(%s).v.p", rc, call.p);
      else if (dbl) buf_printf(&val, "(%s)sp_ffi_dbl_of(%s)", rc, call.p);
      else if (num) buf_printf(&val, "(%s)sp_ffi_int_of(%s)", rc, call.p);
      else                                                          buf_printf(&val, "(%s)(%s).v.i", rc, call.p);
    }
    else if (rt == TY_NIL && num) buf_printf(pb, "%s; %s(); return (%s)0;\n}\n", call.p, dbl ? "sp_ffi_nil_dbl_raise" : "sp_ffi_nil_int_raise", rc);
    else if (rt == TY_NIL) buf_printf(pb, "%s; %sreturn (%s)0;\n}\n", call.p, out, rc);
    else if (num && (ty_is_int_or_float(rt)) && ts->ret_nullable_int) {
      const char *ck = rt == TY_FLOAT ? (dbl ? "sp_ffi_dbl_of_f" : "sp_ffi_int_of_f") : (dbl ? "sp_ffi_dbl_of_i" : "sp_ffi_int_of_i");
      buf_printf(&val, "(%s)%s(%s)", rc, ck, call.p);
    }
    else                   buf_printf(&val, "(%s)(%s)", rc, call.p);
    if (val.p && bracket) buf_printf(pb, "%s _r = %s; %sreturn _r;\n}\n", rc, val.p, out);
    else if (val.p)       buf_printf(pb, "return %s;\n}\n", val.p);
    free(val.p);
  }
  free(call.p);
  return tid;
}

/* Emit a callback-typed ffi argument. It must be a statically resolvable
   method(:name); anything else is rejected loudly (never a silent NULL). */
void emit_ffi_callback_arg(Compiler *c, int cbidx, int argnode, Buf *out) {
  if (is_method_obj_call(c, argnode)) {
    int mi = method_obj_target_mi(c, argnode);
    if (mi >= 0) {
      const char *tid = emit_ffi_cb_trampoline(c, cbidx, mi);
      buf_printf(out, "&__sp_ffi_cb_%s", tid);
      return;
    }
  }
  unsupported(c, argnode, "ffi callback argument (need a statically resolvable method(:name))");
  buf_puts(out, "NULL");
}
