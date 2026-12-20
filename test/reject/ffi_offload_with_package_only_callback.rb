# `package_only: true` lets a callback a bundled package declares leave a
# program's own offload alone. A program's own callback declared so is still
# taken as active: only a package's word is taken for where C calls it back.
module Cb
  ffi_source <<~C
    typedef int (*cb_t)(int);
    int cb_call(cb_t f, int x) { return f(x); }
    int cb_twice(int x) { return x * 2; }
  C
  ffi_callback :cb_t, [:int], :int, package_only: true
  ffi_func :cb_call, [:cb_t, :int], :int
  ffi_func :cb_twice, [:int], :int, offload: true
end
p Cb.cb_twice(2)
