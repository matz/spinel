/* A pure-C host over an --ext-class module that displays a class with its own
   to_s, inspect and to_str, and reopened builtins. */
#include <stdio.h>
#include <string.h>
#include "cd.h"

int main(void) {
  Init_ext_show();
  for (int id = 0; id < 64; id++)
    for (const sp_ext_method *t = sp_ext_methods(id); t && t->name; t++)
      if (!strcmp(t->name, "show")) {
        sp_RbVal out;
        if (sp_ext_send(sp_box_class((sp_Class){ id, 0 }), "show", 0, NULL, &out)) printf("%s\n", sp_poly_to_s(out));
        return 0;
      }
  return 1;
}
