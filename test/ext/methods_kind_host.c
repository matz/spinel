/* A pure-C host over an --ext-class emission of methods with declared
   parameters: each method called with a value of each kind, as its
   argument or as its keyword x. */
#include <stdio.h>
#include <string.h>
#include "k.h"

static sp_RbVal sym(const char *s) { return sp_box_sym(sp_sym_intern(s)); }

typedef struct { sp_RbVal recv; const char *name; int argc; const sp_RbVal *argv; sp_RbVal kw, out; } call_t;
static void call_body(void *p) {
  call_t *c = (call_t *)p;
  if (!sp_ext_send_kw(c->recv, c->name, c->argc, c->argv, c->kw, sp_box_nil(), &c->out)) printf("no method %s\n", c->name);
  else printf("%s -> %s\n", c->name, sp_poly_inspect(c->out));
}
static void call(sp_RbVal recv, const char *name, sp_RbVal x, int keyword) {
  SP_GC_ROOT_RBVAL(x);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  if (keyword) sp_PolyPolyHash_set(h, sym("x"), x);
  call_t ct = { recv, name, keyword ? 0 : 1, &x, keyword ? sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH) : sp_box_nil(), sp_box_nil() };
  const char *cls = 0, *msg = 0;
  if (Init_ext_methods_kind_try(call_body, &ct, &cls, &msg)) printf("%s raised %s: %s\n", name, cls, msg);
}

int main(void) {
  Init_ext_methods_kind();
  int id = 0;
  while (id < 64 && !sp_ext_methods(id)) id++;
  sp_RbVal obj = sp_box_nil();
  SP_GC_ROOT_RBVAL(obj);
  if (!sp_ext_send(sp_box_class((sp_Class){ id, 0 }), "new", 0, NULL, &obj)) { puts("no new"); return 1; }
  static const char *const names[] = { "sym", "cls", "time", "key", "text", "list" };
  for (int m = 0; m < 6; m++) {
    call(obj, names[m], sym("a"), m >= 3);
    call(obj, names[m], sp_box_str_new(sp_str_from_bytes("s", 1)), m >= 3);
    call(obj, names[m], sp_box_int(3), m >= 3);
    call(obj, names[m], sp_box_class((sp_Class){ id, 0 }), m >= 3);
    if (m == 0 || m == 3) call(obj, names[m], sp_box_nil(), m >= 3);
  }
  return 0;
}
