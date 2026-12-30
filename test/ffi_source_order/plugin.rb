module Plugin
  ffi_source <<~C
    int plugin_run(void) { host_box b = { 7 }; return b.v; }
  C
  ffi_func :plugin_run, [], :int
end
