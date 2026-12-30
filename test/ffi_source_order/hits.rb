require_relative "counter"

module Hits
  ffi_source <<~C
    static counter_box hits_box;
    int hits_bump(void) { return counter_bump(&hits_box); }
  C
  ffi_func :hits_bump, [], :int
end
