module Counter
  ffi_source <<~C
    typedef struct { int n; } counter_box;
    static int counter_bump(counter_box *b) { return ++b->n; }
  C
end
