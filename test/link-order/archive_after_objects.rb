# --link archives come after every object on the link line: the --link
# objects, given after the archive here, and the package objects (json's).
# use.o calls into libdemo.a, which ld searches only for what an input
# before it asks for.
require "json"
module LinkOrder
  ffi_func :sp_link_order_use, [:int], :int
end
puts JSON.generate([LinkOrder.sp_link_order_use(20)])
