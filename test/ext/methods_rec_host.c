/* A pure-C host over an --ext-class emission of Structs and Datas: the
   members that sp_ext_record_of tells, read, stored and copied. */
#include <stdio.h>
#include <string.h>
#include "k.h"

static sp_RbVal str(const char *s) { return sp_box_str_new(sp_str_from_bytes(s, (sp_int)strlen(s))); }

/* the module, whose table has the row of the name */
static sp_RbVal class_with(const char *name) {
  for (int id = 0; id < 64; id++)
    for (const sp_ext_method *t = sp_ext_methods(id); t && t->name; t++)
      if (!strcmp(t->name, name)) return sp_box_class((sp_Class){ id, 0 });
  return sp_box_nil();
}
static sp_RbVal make(const char *name) {
  sp_RbVal out = sp_box_nil();
  if (!sp_ext_send(class_with(name), name, 0, NULL, &out)) printf("no method %s\n", name);
  return out;
}
/* the kind and the members of an object, each with its value */
static void show(const char *what, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  const sp_ext_record *r = sp_ext_record_of((int)v.cls_id);
  if (!r) { printf("%s: no record\n", what); return; }
  printf("%s: %s/%d with=%d", what, r->data ? "Data" : "Struct", r->nmembers, r->with != 0);
  for (int i = 0; i < r->nmembers; i++) {
    sp_RbVal m = r->members[i].get(v, 0, NULL);
    printf(" %s%s=%s", r->members[i].name, r->members[i].set ? "*" : "", sp_poly_inspect(m));
  }
  puts("");
}

typedef struct { sp_RbVal obj, arg, out; } with_t;
static void with_body(void *p) {
  with_t *w = (with_t *)p;
  w->out = sp_ext_record_of((int)w->obj.cls_id)->with(w->obj, 1, &w->arg);
}
static sp_RbVal with(sp_RbVal obj, const char *k, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_PolyPolyHash_set(h, sp_box_sym(sp_sym_intern(k)), v);
  with_t w = { obj, sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH), sp_box_nil() };
  const char *cls = 0, *msg = 0;
  if (Init_ext_methods_rec_try(with_body, &w, &cls, &msg)) printf("with raised %s: %s\n", cls, msg);
  return w.out;
}

int main(void) {
  Init_ext_methods_rec();
  sp_RbVal pair = make("pair");
  SP_GC_ROOT_RBVAL(pair);
  show("pair", pair);
  sp_RbVal s = str("new");
  SP_GC_ROOT_RBVAL(s);
  sp_ext_record_of((int)pair.cls_id)->members[1].set(pair, 1, &s);
  show("pair", pair);

  sp_RbVal point = make("point");
  SP_GC_ROOT_RBVAL(point);
  show("point", point);
  sp_RbVal copy = with(point, "label", s);
  SP_GC_ROOT_RBVAL(copy);
  show("copy", copy);
  show("point", point);
  with(point, "nope", s);

  /* the member itself, not the reader of the program */
  sp_RbVal box = make("box");
  SP_GC_ROOT_RBVAL(box);
  show("box", box);
  sp_RbVal tag = sp_box_nil();
  SP_GC_ROOT_RBVAL(tag);
  sp_ext_send(box, "tag", 0, NULL, &tag);
  printf("box.tag: %s\n", sp_poly_inspect(tag));

  show("price", make("price"));
  show("plain", make("plain"));
  printf("module: %d\n", sp_ext_record_of((int)class_with("pair").cls_id) != 0);
  return 0;
}
