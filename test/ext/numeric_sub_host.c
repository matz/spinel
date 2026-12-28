/* numeric_sub_host.c -- the host of test/ext/numeric_sub.rb, compiled with
   --ext-class ExtNumeric::Meters: the methods that the class inherits from
   Numeric run through its table. */
#include <stdio.h>
#include "m.h"

static void call(sp_RbVal recv, const char *name) {
  sp_RbVal out;
  if (sp_ext_send(recv, name, 0, NULL, &out)) printf("%s %s\n", name, sp_poly_inspect(out));
  else printf("no method %s\n", name);
}

int main(void) {
  Init_ext_numeric_sub();
  sp_RbVal m = sp_ExtNumeric_s_make(-3);
  SP_GC_ROOT_RBVAL(m);
  static const char *const names[] = { "to_i", "to_int", "abs", "magnitude", "zero?", "nonzero?", "integer?", "real?", "infinite?" };
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) call(m, names[i]);
  return 0;
}
