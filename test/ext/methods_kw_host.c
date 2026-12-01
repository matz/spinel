/* A pure-C host over an --ext-class emission of methods with keyword
   parameters: the rows of the table, a call with the keywords in a Hash
   (sp_ext_send_kw), a call with no keyword, the errors of a missing and of
   an unknown keyword, a block with a keyword, and `new` of a class whose
   initialize takes keywords. */
#include <stdio.h>
#include <string.h>
#include "k.h"

static sp_RbVal str(const char *s) { return sp_box_str_new(sp_str_from_bytes(s, (sp_int)strlen(s))); }
static sp_RbVal sym(const char *s) { return sp_box_sym(sp_sym_intern(s)); }

/* a Hash of the host for the keywords: up to two pairs of a Symbol and a
   value */
static sp_RbVal kws(const char *k0, sp_RbVal v0, const char *k1, sp_RbVal v1) {
  SP_GC_ROOT_RBVAL(v0);
  SP_GC_ROOT_RBVAL(v1);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  if (k0) sp_PolyPolyHash_set(h, sym(k0), v0);
  if (k1) sp_PolyPolyHash_set(h, sym(k1), v1);
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* the block of the host: it answers its argument plus ten */
static sp_int add_ten(void *cap, sp_int argc, sp_int *args) {
  (void)cap; (void)args;
  sp_RbVal v = argc > 0 ? sp_proc_arg(0) : sp_box_nil();
  sp_proc_ret_set(sp_box_int(sp_poly_arg_int_chk(v) + 10));
  return 0;
}

typedef struct { sp_RbVal recv; const char *name; int argc; const sp_RbVal *argv; sp_RbVal kw, blk; int plain; sp_RbVal out; } call_t;
static void call_body(void *p) {
  call_t *c = (call_t *)p;
  int found = c->plain ? sp_ext_send(c->recv, c->name, c->argc, c->argv, &c->out)
                       : sp_ext_send_kw(c->recv, c->name, c->argc, c->argv, c->kw, c->blk, &c->out);
  if (!found) printf("no method %s\n", c->name);
  /* an object of the program: its class, as its inspect has its address */
  else if (c->out.tag == SP_TAG_OBJ && c->out.cls_id >= 0) printf("%s -> a %s\n", c->name, sp_poly_class_name(c->out));
  else printf("%s -> %s\n", c->name, sp_poly_inspect(c->out));
}
/* a call by name with keywords (plain 0) or through sp_ext_send (plain 1),
   its result shown, or the exception it raises; answers the result */
static sp_RbVal call(sp_RbVal recv, const char *name, int argc, const sp_RbVal *argv, sp_RbVal kw, sp_RbVal blk, int plain) {
  call_t ct = { recv, name, argc, argv, kw, blk, plain, sp_box_nil() };
  const char *cls = 0, *msg = 0;
  if (Init_ext_methods_kw_try(call_body, &ct, &cls, &msg)) printf("%s raised %s: %s\n", name, cls, msg);
  return ct.out;
}

/* the rows of the table of a class: the name, the count of positional
   arguments, a `.` on a singleton method, a `&` on a row that takes the
   block and a `:` on a row that takes keywords */
static void list(int cls_id) {
  const sp_ext_method *m = sp_ext_methods(cls_id);
  if (!m) { puts("no table"); return; }
  for (int i = 0; m->name; m++, i++)
    printf("%s%s%s/%d%s%s", i ? " " : "", m->singleton ? "." : "", m->name, m->argc, m->block ? "&" : "", m->kw ? ":" : "");
  puts("");
}

/* the class value whose table has a row of the name, after the class
   `after` (nil for the first one) */
static sp_RbVal class_with(const char *name, sp_RbVal after) {
  for (int id = after.tag == SP_TAG_NIL ? 0 : (int)after.cls_id + 1; id < 64; id++)
    for (const sp_ext_method *t = sp_ext_methods(id); t && t->name; t++)
      if (!strcmp(t->name, name)) return sp_box_class((sp_Class){ id, 0 });
  return sp_box_nil();
}

int main(void) {
  Init_ext_methods_kw();
  sp_RbVal nil = sp_box_nil();
  sp_RbVal mailer = class_with("need", nil);
  list((int)mailer.cls_id);
  /* `new` of a class whose initialize has a required keyword */
  sp_RbVal kw = kws("host", str("h"), NULL, nil);
  SP_GC_ROOT_RBVAL(kw);
  sp_RbVal m = call(mailer, "new", 0, NULL, kw, nil, 0);
  SP_GC_ROOT_RBVAL(m);
  /* two Strings of the host for one call: each is rooted before the next
     one is made */
  sp_RbVal to = str("t");
  SP_GC_ROOT_RBVAL(to);
  sp_RbVal from = str("f");
  SP_GC_ROOT_RBVAL(from);
  sp_RbVal a[4] = { str("msg"), sp_box_int(7), sp_box_int(8), sp_box_int(9) };
  SP_GC_ROOT_RBVAL(a[0]);
  sp_RbVal blk = sp_box_proc(sp_proc_new((void *)add_ten, NULL, NULL));
  SP_GC_ROOT_RBVAL(blk);

  /* an optional keyword: with none (both entries), with one, an unknown
     one, a value that is no Hash, and a wrong count of positionals */
  call(m, "deliver", 1, a, nil, nil, 1);
  call(m, "deliver", 1, a, nil, nil, 0);
  kw = kws("retries", sp_box_int(1), NULL, nil);
  call(m, "deliver", 1, a, kw, nil, 0);
  kw = kws("nope", sp_box_int(1), NULL, nil);
  call(m, "deliver", 1, a, kw, nil, 0);
  call(m, "deliver", 1, a, a[0], nil, 0);
  kw = kws("retries", sp_box_int(1), NULL, nil);
  call(m, "deliver", 0, a, kw, nil, 0);

  /* required keywords: both, one missing, and none through sp_ext_send */
  kw = kws("to", to, "from", from);
  call(m, "need", 0, NULL, kw, nil, 0);
  kw = kws("to", to, NULL, nil);
  call(m, "need", 0, NULL, kw, nil, 0);
  call(m, "need", 0, NULL, nil, nil, 1);

  /* optional and rest positionals before the keywords, and a **rest */
  kw = kws("k", sp_box_int(5), NULL, nil);
  call(m, "mixed", 1, a, kw, nil, 0);
  kw = kws("k", sp_box_int(5), "z", sp_box_int(6));
  call(m, "mixed", 4, a, kw, nil, 0);

  /* a block and a keyword, and the same call with no keyword */
  kw = kws("sep", str("+"), NULL, nil);
  call(m, "parts", 0, NULL, kw, blk, 0);
  call(m, "parts", 1, a + 1, nil, blk, 0);

  /* a method with no keyword parameter: the Hash is its positional
     argument; with no keyword the count is wrong */
  kw = kws("b", sp_box_int(1), "a", sp_box_int(2));
  call(m, "plain", 0, NULL, kw, nil, 0);
  call(m, "plain", 0, NULL, nil, nil, 0);

  /* `**nil`: no keyword and no argument, the Hash as the positional
     argument, and the Hash as the keywords, which the method refuses */
  call(m, "strict", 0, NULL, nil, nil, 0);
  call(m, "strict", 1, &kw, nil, nil, 0);
  call(m, "strict", 0, NULL, kw, nil, 0);

  /* a private method */
  call(m, "secret", 0, NULL, nil, nil, 0);

  /* a singleton method, and `new` with the keywords of initialize */
  kw = kws("port", sp_box_int(26), NULL, nil);
  sp_RbVal l = call(mailer, "local", 0, NULL, kw, nil, 0);
  SP_GC_ROOT_RBVAL(l);
  call(l, "deliver", 1, a, nil, nil, 1);
  kw = kws("host", str("made"), "port", sp_box_int(9));
  sp_RbVal n = call(mailer, "new", 0, NULL, kw, nil, 0);
  SP_GC_ROOT_RBVAL(n);
  call(n, "deliver", 1, a, nil, nil, 1);
  call(mailer, "new", 0, NULL, nil, nil, 1);
  kw = kws("host", str("x"), "nope", sp_box_int(9));
  call(mailer, "new", 0, NULL, kw, nil, 0);

  /* a class that inherits the initialize, and defines deliver again */
  sp_RbVal bulk = class_with("deliver", mailer);
  list((int)bulk.cls_id);
  kw = kws("host", str("b"), NULL, nil);
  sp_RbVal b = call(bulk, "new", 0, NULL, kw, nil, 0);
  SP_GC_ROOT_RBVAL(b);
  kw = kws("tag", str("t"), NULL, nil);
  call(b, "deliver", 1, a, kw, nil, 0);

  /* the calls of the program */
  call(class_with("check", nil), "check", 0, NULL, nil, nil, 1);
  return 0;
}
