/*
** sp_dtoa.c - Spinel additions on top of imported mruby fp_uscale.c
** (mruby_dtoa.inc).
*/

#include "mruby_dtoa.inc"

#ifndef MRB_NO_FLOAT

/* Spinel addition (not in mruby's fp_uscale.c): expose the shortest-round-trip
   significant digits and the decimal exponent of the leading digit, so callers
   can apply their own fixed/scientific layout (Ruby's Float#to_s threshold
   differs from %g's). `digs` gets the NUL-terminated significant digits, *nd
   their count; the return value is the base-10 exponent of digs[0]. Only for a
   finite non-zero f (the caller handles 0/inf/nan). */
int sp_float_shortest(double f, char *digs, int *nd) {
  uint64_t d; int p;
  shortest(f, &d, &p);
  int n = count_digits(d);
  format_base10(digs, n, d);
  digs[n] = '\0';
  *nd = n;
  return p + n - 1;
}

#endif /* MRB_NO_FLOAT */
