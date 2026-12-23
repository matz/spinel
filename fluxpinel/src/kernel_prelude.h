/* kernel_prelude.h -- the start of the TU of the host build, before the
   kernel (docs/design.md, section 3.6).

   The runtime names a class value through sp_class_to_s, which the kernel
   defines for its own classes only. This file includes spinel_rt.h before
   the kernel does, under another name for that function, so that the
   runtime calls fx_class_to_s_any (fx_tu.c). The kernel then defines
   sp_class_to_s, and fx_class_to_s_any calls it for a class of the
   kernel.

   The defines are those that the kernel gives before its include of
   spinel_rt.h, which the Makefile copies to kernel_defines.h, so that
   both see one spinel_rt.h. They depend on the program, for example
   SP_TU_REOPENS_BUILTIN_CLASS for a program that reopens File.

   SP_TU_BIVAR_USER is here too, as in fx_tu.h: the kernel gives it only
   for a program that sets an ivar by a computed name, and the walker
   needs it for the ivars of an object of a subclass of a native class. */

#include "kernel_defines.h"
#ifndef SP_TU_BIVAR_USER
#define SP_TU_BIVAR_USER 1
#endif
#define sp_class_to_s fx_class_to_s_any
#include "spinel_rt.h"
#undef sp_class_to_s
