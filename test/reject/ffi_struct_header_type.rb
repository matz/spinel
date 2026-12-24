# div_t.rem is an int. Even an unused selected field must match the header.
module Native
  ffi_struct :div_t, [[:rem, :double]], "stdlib.h"
end
