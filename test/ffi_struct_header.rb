# spinel: not-cruby -- native FFI members use the platform header.
module Native
  ffi_struct :div_t, [[:rem, :int]], "stdlib.h"
  ffi_func :free, [:ptr], :void
  ffi_source "int check_div(void *p) { return ((div_t *)p)->rem; }"
  ffi_func :check_div, [:ptr], :int
end
p = Native.div_t_new
Native.div_t_set_rem(p, 17)
puts Native.check_div(p)
Native.free(p)
