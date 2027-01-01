/* A pure-C host over an --ext-class module whose methods nothing in the
   program calls: a bare call in one runs the def the loaded program has,
   and the one another of them has made since. */
#include <stdio.h>
#include <string.h>
#include "tk.h"

static sp_RbVal class_with(const char *name) {
  for (int id = 0; id < 64; id++)
    for (const sp_ext_method *t = sp_ext_methods(id); t && t->name; t++)
      if (!strcmp(t->name, name)) return sp_box_class((sp_Class){ id, 0 });
  return sp_box_nil();
}

static void call(const char *name) {
  sp_RbVal out, a = sp_box_int(3);
  if (sp_ext_send(class_with(name), name, 1, &a, &out)) printf("%s -> %s\n", name, sp_poly_inspect(out));
  else printf("no method %s\n", name);
}

int main(void) {
  Init_ext_top_def();
  call("x");
  call("y");
  call("remake");
  call("y");
  return 0;
}
