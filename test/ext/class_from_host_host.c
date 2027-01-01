#include <stdio.h>
#include "ch.h"
static void body(void *p) {
  (void)p;
  sp_RbVal item = sp_ExtClassFromHost_s_sample();
  SP_GC_ROOT_RBVAL(item);
  sp_RbVal text = sp_box_str_new(SPL("host"));
  SP_GC_ROOT_RBVAL(text);
  sp_RbVal made = sp_ExtClassFromHost_s_build(sp_box_class((sp_Class){ item.cls_id, 0 }), text);
  puts(made.cls_id == item.cls_id ? "Item" : "another class");
}
int main(void) {
  Init_ext_class_from_host();
  const char *cls = 0, *msg = 0;
  if (Init_ext_class_from_host_try(body, 0, &cls, &msg)) printf("%s: %s\n", cls, msg);
  return 0;
}
