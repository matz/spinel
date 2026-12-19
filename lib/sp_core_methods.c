/* Core instance-method reflection for a class or name known at run time.
   Keep the index in its own archive member, out of programs with only
   compile-time queries. Generated from the same rows as core_method_vis. */
#include <string.h>
#define SP_CORE_METHODS
#include "spinel_rt_responds_generated.h"

static int sp_core_class_index(const char *cls) {
  int lo = 0, hi = sizeof sp_core_classes / sizeof sp_core_classes[0];
  while (lo < hi) {
    int k = (lo + hi) / 2;
    int cmp = strcmp(cls, sp_core_classes[k].name);
    if (!cmp) return k;
    if (cmp < 0) hi = k;
    else lo = k + 1;
  }
  return -1;
}

/* Visibility bit (1 public, 2 protected, 4 private), zero for absent
   or undefined, -1 for a class outside the core table. Only a lookup that
   reaches Object can see a program's top-level or Kernel definitions. */
int sp_core_method_vis(const char *cls, const char *name, int inherit, int *via_object) {
  int k = sp_core_class_index(cls);
  if (k < 0) return -1;
  *via_object = 0;
  int first = sp_core_classes[k].chain;
  int end = inherit ? sp_core_classes[k].limit : first + 1;
  for (int i = first; i < end; i++) {
    int owner = sp_core_ancestors[i];
    if (!strcmp(sp_core_classes[owner].name, "Object")) *via_object = 1;
    int lo = sp_core_classes[owner].first, hi = sp_core_classes[owner].end;
    while (lo < hi) {
      int mid = (lo + hi) / 2;
      int cmp = strcmp(name, sp_core_methods[mid].name);
      if (!cmp) {
#ifdef __APPLE__
        /* CRuby 4.0's Darwin configure probe disables the deprecated
           syscall. io.c keeps a private rb_f_notimplement entry, listed
           in private_instance_methods but absent to method_defined?. */
        if (!strcmp(name, "syscall") && !strcmp(sp_core_classes[owner].name, "Kernel")) return 0;
#endif
        return sp_core_methods[mid].vis;
      }
      if (cmp < 0) hi = mid;
      else lo = mid + 1;
    }
  }
  return 0;
}
