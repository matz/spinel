module Shared
  ffi_source <<~C
    typedef struct { int v; } shared_box;
    static int shared_get(const shared_box *b) { return b->v; }
  C
end
