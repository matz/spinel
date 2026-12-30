/* names_host.c -- the host of test/ext/names.rb, compiled with --ext-class
   of one class: each class's names, sorted, `.` for one of the class side
   and the class that has it where that is another. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "m.h"

static int by_text(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int main(void) {
  Init_ext_names();
  for (int id = 0; id < 64; id++) {
    const char *cls = sp_class_to_s((sp_Class){ id, 0 });
    if (!cls || !*cls) break;
    const sp_ext_name *r = sp_ext_names(id);
    static char rows[64][128];
    int n = 0;
    for (; r && r->name; r++, n++) {
      if (r->owner == id) snprintf(rows[n], sizeof rows[n], "%s%s", r->singleton ? "." : "", r->name);
      else snprintf(rows[n], sizeof rows[n], "%s%s^%s", r->singleton ? "." : "", r->name, sp_class_to_s((sp_Class){ r->owner, 0 }));
    }
    qsort(rows, (size_t)n, sizeof rows[0], by_text);
    printf("%s:", cls);
    for (int i = 0; i < n; i++) printf(" %s", rows[i]);
    puts("");
  }
  for (const sp_ext_name *r = sp_ext_names(-1); r && r->name; r++) printf("top level: %s\n", r->name);
  /* the text of a file of the program */
  static char text[8192];
  FILE *f = fopen("test/ext/names.rb", "rb");
  size_t len = f ? fread(text, 1, sizeof text, f) : 0;
  if (f) fclose(f);
  printf("%d %d %d\n", sp_ext_compiled_source(text, len), sp_ext_compiled_source(text, len - 1), sp_ext_compiled_source("", 0));
  return 0;
}
