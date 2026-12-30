require_relative "shared"

module One
  ffi_source <<~C
    int one_get(void) { shared_box b = { 1 }; return shared_get(&b); }
  C
  ffi_func :one_get, [], :int
end
