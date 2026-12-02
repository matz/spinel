/* lib/sp_format_nf.c -- String#% without the float conversions.

   The codegen calls sp_str_format_polyarr_nf in place of
   sp_str_format_polyarr where the format is a literal with no %f %e %E %g
   %G %a %A, so the float arm can never run there. Compiled from the same
   body (lib/sp_format_polyarr.inc) with that arm left out, in an object of
   its own: a program whose formats are all such literals links neither the
   float parser (sp_str_to_f_strict, strtod) nor the float printer
   (sp_snprintf_ruby_float), and one that never calls it does not link it. */
/* the header as a host, as lib/sp_poly_cold.c includes it: the symbol and
   class-name tables are the program's, reached through its hooks */
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_poly_cold_sym_to_s
#define sp_class_to_s sp_poly_cold_class_to_s
#define sp_sym_intern sp_poly_cold_sym_intern
#define sp_sym_intern_n sp_poly_cold_sym_intern_n
#include "spinel_rt.h"

#define SP_FMT_LINKAGE
#define SP_FMT_NO_FLOAT 1
#define SP_FMT_FN sp_str_format_polyarr_nf
#include "sp_format_polyarr.inc"
