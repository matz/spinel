require_relative "counter"

module Late
  ffi_source <<~C
    static counter_box late_box;
    int late_bump(void) { return counter_bump(&late_box) * 10; }
  C
  ffi_func :late_bump, [], :int
end
