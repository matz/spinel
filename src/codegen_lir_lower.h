/* codegen_lir_lower.h -- Layer 2 adapter: lower a Spinel method to typed LIR and
   print it to C (#20000).

   This header bridges compiler tables (Compiler, Scope) to the compiler-free
   LIR core (lir.h). Keeping it separate from lir.h preserves the build-enforced
   air gap so lir.o + lir_plan.o + lir_emit.o link without any compiler object. */
#ifndef SPINEL_CODEGEN_LIR_LOWER_H
#define SPINEL_CODEGEN_LIR_LOWER_H

#include "compiler.h"
#include "sp_buf.h"

/* Attempt to lower, verify, plan, and print method `s` through LIR.
   Returns 1 if `s` was emitted into `out`, or 0 if refused (leaving `out`
   untouched so the legacy emitter writes the method as before). */
int lir_emit_method(Compiler *c, Scope *s, int in_root_context, Buf *out);

#endif /* SPINEL_CODEGEN_LIR_LOWER_H */
