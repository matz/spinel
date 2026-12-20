/* A pure-C host over the scalar_param_* libraries: fit stores a Holder of
   a Forest or a Learner by its argument, and sum answers 1 for a Forest
   and 2 for a Learner. SP_LIB names the library's module (ExtSPI, ExtSPF,
   ExtSPB), SP_A and SP_B a Forest's and a Learner's argument. */
#include <stdio.h>
#include "s.h"

#define SP_CAT3(a, b, c) a##b##c
#define SP_ENTRY(m, n) SP_CAT3(sp_, m, n)

int main(void) {
  Init_ext_scalar_param();
  printf("%lld ", (long long)SP_ENTRY(SP_LIB, _s_fit)(SP_A));
  printf("%lld\n", (long long)SP_ENTRY(SP_LIB, _s_sum)(SP_A));
  printf("%lld ", (long long)SP_ENTRY(SP_LIB, _s_fit)(SP_B));
  printf("%lld\n", (long long)SP_ENTRY(SP_LIB, _s_sum)(SP_B));
  return 0;
}
