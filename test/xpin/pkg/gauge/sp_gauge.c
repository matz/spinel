/* The C code of the package gauge. */
#include <stdint.h>
#include <stdio.h>

intptr_t sp_gauge_scale(intptr_t value, intptr_t factor) {
  return value * factor + 1;
}

const char *sp_gauge_label(const char *name, intptr_t value) {
  static char out[64];
  snprintf(out, sizeof out, "%s=%ld", name, (long)value);
  return out;
}
