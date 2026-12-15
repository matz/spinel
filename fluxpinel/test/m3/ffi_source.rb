# ffi_source: a C fragment that a module carries. spinel compiles it into
# the program; Fluxpinel compiles it at the first call that needs it.
# .expected is the output of this program compiled by spinel.

module Tiny
  ffi_cflags "-DTINY_SCALE=3"
  ffi_source <<~C
    #include <stdint.h>
    /* a static helper of the fragment, which only the fragment calls */
    static intptr_t tiny_scale(intptr_t n) { return n * TINY_SCALE; }
    intptr_t tiny_scaled(intptr_t n) { return tiny_scale(n); }
  C
  ffi_func :tiny_scaled, [:long], :long

  # a second fragment of the module, after its first ffi_func
  ffi_source <<~C
    const char *tiny_bytes(void) {
      sp_ffi_bin_len = 4;
      return "a\\0b\\xff";
    }
    const char *tiny_greet(const char *name) {
      static char buf[64];
      snprintf(buf, sizeof buf, "hello, %s", name);
      return buf;
    }
  C
  ffi_func :tiny_bytes, [], :binstr
  ffi_func :tiny_greet, [:str], :str
end

p Tiny.tiny_scaled(14)
s = Tiny.tiny_bytes
p s, s.bytesize, s.encoding
p Tiny.tiny_greet("ffi_source")

# a module whose fragment runs after the first compile: it goes in an
# object of its own
module Later
  ffi_source <<~C
    double later_half(double x) { return x / 2; }
  C
  ffi_func :later_half, [:double], :double
end

p Later.later_half(5.0)
p Tiny.tiny_scaled(-2)
