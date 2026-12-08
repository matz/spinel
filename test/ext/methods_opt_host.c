/* A pure-C host over an --ext-class emission of methods with optional and
   rest parameters: the rows of the table, a call with each count of
   arguments, and the ArgumentError of a count no row takes. */
#include <stdio.h>
#include <string.h>
#include "m.h"

static void call(sp_RbVal recv, const char *name, int argc, const sp_RbVal *argv) {
  sp_RbVal out;
  if (sp_ext_send(recv, name, argc, argv, &out)) printf("%s\n", sp_poly_inspect(out));
  else printf("no method %s\n", name);
}

typedef struct { sp_RbVal recv; const char *name; int argc; const sp_RbVal *argv; } call_t;
static void call_body(void *p) {
  call_t *c = (call_t *)p;
  call(c->recv, c->name, c->argc, c->argv);
}
static void try_call(sp_RbVal recv, const char *name, int argc, const sp_RbVal *argv) {
  call_t ct = { recv, name, argc, argv };
  const char *cls = 0, *msg = 0;
  if (Init_ext_methods_opt_try(call_body, &ct, &cls, &msg)) printf("raised %s: %s\n", cls, msg);
}

/* the rows of the table of recv's class: the name, the arity (negative for
   a row that takes that many arguments or more, as Method#arity counts),
   and a `.` on a singleton method */
static void list(sp_RbVal recv) {
  const sp_ext_method *m = sp_ext_methods((int)recv.cls_id);
  if (!m) { puts("no table"); return; }
  for (int i = 0; m->name; m++, i++) printf("%s%s%s/%d", i ? " " : "", m->singleton ? "." : "", m->name, m->argc);
  puts("");
}

int main(void) {
  Init_ext_methods_opt();
  sp_RbVal r = sp_ExtOpt_s_make();
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal a[4] = { sp_box_int(1), sp_box_int(2), sp_box_int(3), sp_box_int(4) };
  sp_RbVal out;
  list(r);
  /* the default, the optional argument, and the rest after it */
  sp_ext_send(r, "where", 0, NULL, &out);
  sp_ext_send(r, "where", 1, a, &out);
  sp_ext_send(r, "where", 4, a, &out);
  /* a rest parameter alone */
  sp_ext_send(r, "order", 0, NULL, &out);
  sp_ext_send(r, "order", 3, a, &out);
  /* the method of the named class, not the one of its ancestor */
  sp_ext_send(r, "lim", 1, a, &out);
  call(r, "show", 0, NULL);
  try_call(r, "lim", 0, NULL);
  /* a singleton method, on the class value */
  sp_RbVal k = sp_box_class((sp_Class){ r.cls_id, 0 });
  call(k, "pick", 1, a);
  call(k, "pick", 2, a);
  try_call(k, "pick", 0, NULL);
  try_call(k, "pick", 3, a);
  sp_RbVal sx = sp_box_str_new(sp_str_from_bytes("x", 1));
  SP_GC_ROOT_RBVAL(sx);
  sp_RbVal sym_z[2] = { a[0], sp_box_sym(sp_sym_intern("zz")) };
  call(k, "sym", 1, a);
  call(k, "sym", 2, sym_z);
  call(k, "vt", 1, a);
  /* a method of a module the class includes, and of a module that module
     includes: neither module is in the list */
  call(r, "tag", 0, NULL);
  call(r, "tag", 1, a);
  call(r, "tag", 2, a);
  try_call(r, "tag", 3, a);
  call(r, "deep", 0, NULL);
  call(r, "deep", 1, a);
  /* a module the top level mixes in, with the class as the receiver */
  call(r, "extra", 0, NULL);
  call(r, "extra", 1, a);
  /* a module of the leaf name of an included one, which the class does
     not include */
  call(r, "alt", 0, NULL);
  /* not in the table: private */
  call(r, "hid", 0, NULL);
  /* a keyword parameter: a call with no keyword takes the default */
  call(r, "kw", 0, NULL);
  sp_RbVal sy = sp_box_sym(sp_sym_intern("y")), nil = sp_box_nil();
  sp_RbVal int_7[2] = { a[0], sp_box_int(7) }, int_y[2] = { a[0], sy }, int_n[2] = { a[0], nil };
  call(k, "opt_int", 2, int_7);
  try_call(k, "opt_int", 2, int_y);
  try_call(k, "opt_int", 2, int_n);
  sp_RbVal flt_x[2] = { a[0], sp_box_float(2.5) }, flt_y[2] = { a[0], sy };
  call(k, "opt_flt", 2, flt_x);
  try_call(k, "opt_flt", 2, flt_y);
  try_call(k, "opt_flt", 2, int_n);
  call(k, "opt_nint", 2, int_7);
  try_call(k, "opt_nint", 2, int_y);
  call(k, "opt_nint", 2, int_n);
  call(k, "opt_nflt", 2, flt_x);
  try_call(k, "opt_nflt", 2, flt_y);
  call(k, "opt_nflt", 2, int_n);
  sp_RbVal bool_t[2] = { a[0], sp_box_bool(1) }, bool_0[2] = { a[0], sp_box_int(0) };
  call(k, "opt_bool", 2, bool_t);
  call(k, "opt_bool", 2, bool_0);
  call(k, "opt_bool", 2, int_n);
  sp_RbVal ab = sp_box_str_new(sp_str_from_bytes("ab", 2));
  SP_GC_ROOT_RBVAL(ab);
  sp_RbVal str_ab[2] = { a[0], ab };
  call(k, "opt_str", 2, str_ab);
  puts(sp_poly_inspect(ab));
  try_call(k, "opt_str", 2, int_7);
  try_call(k, "opt_str", 2, int_n);
  sp_IntArray *ia = sp_IntArray_new();
  SP_GC_ROOT(ia);
  sp_IntArray_push(ia, 4); sp_IntArray_push(ia, 5);
  sp_RbVal ia_ok[2] = { a[0], sp_box_int_array(ia) }, ia_s[2] = { a[0], sx };
  SP_GC_ROOT_RBVAL(ia_ok[1]);
  call(k, "opt_ia", 2, ia_ok);
  try_call(k, "opt_ia", 2, ia_s);
  try_call(k, "opt_ia", 2, int_n);
  sp_FloatArray *fa = sp_FloatArray_new();
  SP_GC_ROOT(fa);
  sp_FloatArray_push(fa, 0.25); sp_FloatArray_push(fa, 0.5);
  sp_RbVal fa_ok[2] = { a[0], sp_box_float_array(fa) };
  SP_GC_ROOT_RBVAL(fa_ok[1]);
  call(k, "opt_fa", 2, fa_ok);
  try_call(k, "opt_fa", 2, ia_s);
  try_call(k, "opt_fa", 2, int_n);
  sp_StrArray *sa = sp_StrArray_new();
  SP_GC_ROOT(sa);
  sp_StrArray_push_e(sa, sp_String_new_shared(sp_str_from_bytes("x", 1)));
  sp_StrArray_push_e(sa, sp_String_new_shared(sp_str_from_bytes("z", 1)));
  sp_RbVal sa_ok[2] = { a[0], sp_box_str_array(sa) };
  SP_GC_ROOT_RBVAL(sa_ok[1]);
  call(k, "opt_sa", 2, sa_ok);
  try_call(k, "opt_sa", 2, ia_s);
  try_call(k, "opt_sa", 2, int_n);
  sp_PolyArray *pa = sp_PolyArray_new();
  SP_GC_ROOT(pa);
  sp_PolyArray_push(pa, a[0]); sp_PolyArray_push(pa, sx); sp_PolyArray_push(pa, nil);
  sp_RbVal pa_ok[2] = { a[0], sp_box_poly_array(pa) };
  SP_GC_ROOT_RBVAL(pa_ok[1]);
  call(k, "opt_pa", 2, pa_ok);
  try_call(k, "opt_pa", 2, ia_s);
  try_call(k, "opt_pa", 2, int_n);
  sp_RbVal base;
  sp_ext_send(k, "mk_base", 0, NULL, &base);
  SP_GC_ROOT_RBVAL(base);
  sp_RbVal rel;
  sp_ext_send(k, "new", 0, NULL, &rel);
  SP_GC_ROOT_RBVAL(rel);
  sp_RbVal obj_b[2] = { a[0], base }, obj_r[2] = { a[0], rel };
  call(k, "opt_obj", 2, obj_b);
  call(k, "opt_obj", 2, obj_r);
  try_call(k, "opt_obj", 2, int_7);
  try_call(k, "opt_obj", 2, int_n);
  return 0;
}
