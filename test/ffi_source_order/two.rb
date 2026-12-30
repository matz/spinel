require_relative "shared"

module Two
  ffi_source <<~C
    int two_get(void) { shared_box b = { 2 }; return shared_get(&b); }
  C
  ffi_func :two_get, [], :int
end
