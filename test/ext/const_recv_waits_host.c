/* A pure-C host over const_recv_waits.rb: fit stores a Holder of a Forest
   (an odd argument) or a Learner, and kind answers 1 for a Forest and 2 for
   a Learner. */
#include <stdio.h>
#include "c.h"

int main(void) {
  Init_ext_crw();
  sp_RbVal three = sp_box_int(3), four = sp_box_int(4);
  sp_ExtCRW_s_fit(three);
  printf("%lld\n", (long long)sp_ExtCRW_s_kind(three));
  sp_ExtCRW_s_fit(four);
  printf("%lld\n", (long long)sp_ExtCRW_s_kind(four));
  return 0;
}
