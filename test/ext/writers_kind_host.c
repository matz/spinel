/* A pure-C host that stores into the attrs of a program's objects: a value
   the field holds is stored, and one it cannot hold raises TypeError and
   leaves the field as it was. */
#include <stdio.h>
#include <string.h>
#include "k.h"

static sp_RbVal str(const char *s) { return sp_box_str_new(sp_str_from_bytes(s, (sp_int)strlen(s))); }

/* the module, whose table has the row of the name */
static sp_RbVal make(const char *name) {
  sp_RbVal out = sp_box_nil();
  for (int id = 0; id < 64; id++)
    for (const sp_ext_method *t = sp_ext_methods(id); t && t->name; t++)
      if (!strcmp(t->name, name)) { sp_ext_send(sp_box_class((sp_Class){ id, 0 }), name, 0, NULL, &out); return out; }
  printf("no method %s\n", name);
  return out;
}

typedef struct { sp_RbVal obj, arg; const char *name; int member; } set_t;
static void set_body(void *p) {
  set_t *s = (set_t *)p;
  sp_RbVal out;
  if (s->member >= 0) sp_ext_record_of((int)s->obj.cls_id)->members[s->member].set(s->obj, 1, &s->arg);
  else {
    char w[32];
    snprintf(w, sizeof w, "%s=", s->name);
    if (!sp_ext_send(s->obj, w, 1, &s->arg, &out)) printf("no writer %s\n", w);
  }
}
static void set(sp_RbVal obj, const char *name, int member, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(v);
  set_t s = { obj, v, name, member };
  const char *cls = 0, *msg = 0;
  printf("%s = %s: ", name, sp_poly_inspect(v));
  if (Init_ext_writers_try(set_body, &s, &cls, &msg)) printf("%s, ", cls);
  sp_RbVal now = sp_box_nil();
  SP_GC_ROOT_RBVAL(now);
  sp_ext_send(obj, name, 0, NULL, &now);
  /* (the times differ from run to run) */
  printf("%s\n", strcmp(name, "tms") ? sp_poly_inspect(now) : sp_poly_class_name(now));
}

static void with_body(void *p) {
  set_t *s = (set_t *)p;
  s->obj = sp_ext_record_of((int)s->obj.cls_id)->with(s->obj, 1, &s->arg);
}
/* the copy of a Data with one member replaced */
static void with(sp_RbVal obj, const char *name, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_PolyPolyHash_set(h, sp_box_sym(sp_sym_intern(name)), v);
  set_t s = { obj, sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH), name, 0 };
  const char *cls = 0, *msg = 0;
  printf("with %s: %s = ", name, sp_poly_inspect(v));
  if (Init_ext_writers_try(with_body, &s, &cls, &msg)) printf("%s\n", cls);
  else printf("%s\n", sp_poly_inspect(s.obj));
}

static void ivar_body(void *p) {
  set_t *s = (set_t *)p;
  s->member = sp_ext_ivar_set(s->obj, s->name, s->arg);
}
/* a field stored in by its name, with what the program then reads */
static void ivar(sp_RbVal obj, const char *name, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(v);
  set_t s = { obj, v, name, 0 };
  const char *cls = 0, *msg = 0;
  printf("ivar %s = %s: ", name, sp_poly_inspect(v));
  if (Init_ext_writers_try(ivar_body, &s, &cls, &msg)) printf("%s: %s, ", cls, msg);
  else printf("%d, ", s.member);
  sp_RbVal now = sp_box_nil();
  SP_GC_ROOT_RBVAL(now);
  sp_ext_send(obj, "all", 0, NULL, &now);
  printf("%s\n", sp_poly_inspect(now));
}

int main(void) {
  Init_ext_writers();
  sp_RbVal all = make("all");
  SP_GC_ROOT_RBVAL(all);
  sp_RbVal s = str("new");
  SP_GC_ROOT_RBVAL(s);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_int(5));
  sp_RbVal list = sp_box_poly_array(a);
  sp_RbVal sym = sp_box_sym(sp_sym_intern("b"));

  set(all, "int", -1, sp_box_int(2));
  set(all, "int", -1, s);
  set(all, "float", -1, sp_box_float(2.5));
  set(all, "float", -1, s);
  set(all, "str", -1, s);
  set(all, "str", -1, sp_box_int(5));
  set(all, "str", -1, sym);
  set(all, "sym", -1, sym);
  set(all, "sym", -1, sp_box_int(5));
  set(all, "flag", -1, sp_box_bool(0));
  set(all, "flag", -1, sp_box_int(5));
  set(all, "list", -1, list);
  set(all, "list", -1, sp_box_int(5));
  set(all, "map", -1, sp_box_int(5));
  set(all, "leaf", -1, sp_box_int(5));
  set(all, "span", -1, sp_box_int(5));
  set(all, "span", -1, sp_box_nil());
  set(all, "tms", -1, sp_box_int(5));
  /* an Integer in the form of a big one, whose value fits */
  set(all, "int", -1, sp_box_bigint(sp_bigint_new_int(6)));
  set(all, "float", -1, sp_box_bigint(sp_bigint_new_int(6)));
  /* nil: taken where the program has one in the field itself (maybe, own) */
  set(all, "int", -1, sp_box_nil());
  set(all, "str", -1, sp_box_nil());
  set(all, "list", -1, sp_box_nil());
  set(all, "map", -1, sp_box_nil());
  set(all, "leaf", -1, sp_box_nil());
  set(all, "time", -1, sp_box_nil());
  set(all, "re", -1, sp_box_nil());
  set(all, "own", -1, sp_box_nil());
  set(all, "maybe", -1, sp_box_int(8));
  set(all, "maybe", -1, s);
  set(all, "maybe", -1, sp_box_nil());
  set(all, "any", -1, s);
  set(all, "any", -1, sp_box_int(5));

  /* a member, by its writer and by the record of its class */
  sp_RbVal pair = make("pair");
  SP_GC_ROOT_RBVAL(pair);
  set(pair, "right", -1, sp_box_int(5));
  set(pair, "right", 1, sp_box_int(6));
  set(pair, "left", 0, s);
  set(pair, "left", 0, list);
  set(pair, "right", 1, s);

  sp_RbVal point = make("point");
  SP_GC_ROOT_RBVAL(point);
  with(point, "x", sp_box_int(9));
  with(point, "x", s);
  with(point, "label", s);
  with(point, "label", sp_box_int(5));

  /* an Integer for a Float: a big one as Integer#to_f has it */
  sp_RbVal big = sp_box_bigint(sp_bigint_shl(sp_bigint_new_int(1), 70));
  SP_GC_ROOT_RBVAL(big);
  set(all, "float", -1, big);
  sp_RbVal speed = make("speed");
  SP_GC_ROOT_RBVAL(speed);
  with(speed, "v", sp_box_int(2));
  with(speed, "v", big);
  with(speed, "v", s);

  sp_RbVal hidden = make("hidden");
  SP_GC_ROOT_RBVAL(hidden);
  ivar(hidden, "@float", sp_box_float(2.5));
  ivar(hidden, "@float", sp_box_int(3));
  ivar(hidden, "@float", big);
  ivar(hidden, "@float", s);
  ivar(hidden, "@float", sp_box_nil());
  ivar(hidden, "@sym", sym);
  ivar(hidden, "@sym", s);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_PolyPolyHash_set(h, s, sp_box_int(7));
  ivar(hidden, "@map", sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH));
  sp_PolyPolyHash_set(h, s, sym);
  ivar(hidden, "@map", sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH));
  ivar(hidden, "@map", list);
  ivar(hidden, "@span", list);
  /* nil, where the program never has one */
  ivar(hidden, "@map", sp_box_nil());
  ivar(hidden, "@span", sp_box_nil());
  /* a field only nil is stored in, one the program reads and never sets, and no field at all */
  ivar(hidden, "@none", sp_box_nil());
  ivar(hidden, "@none", s);
  ivar(hidden, "@unset", s);
  ivar(hidden, "@other", s);
  ivar(list, "@float", s);
  return 0;
}
