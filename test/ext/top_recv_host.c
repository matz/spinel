/* A pure-C host over an ext-init library whose top level calls a top-level
   method on main and on another object. */
#include <stdio.h>
#include "t.h"

int main(void) {
  Init_ext_top_recv();
  printf("%lld\n", (long long)sp_ExtTopRecv_s_go(2LL));
  return 0;
}
