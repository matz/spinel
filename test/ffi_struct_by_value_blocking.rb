# spinel: not-cruby -- the spinel-native FFI DSL; the .expected is authored
# An ffi_struct passed by value through the call forms that move arguments
# out to temps: `blocking: true` (whose struct argument is read, and a nil
# refused, ahead of sp_native_enter, and whose answer is copied out after
# sp_native_leave) and a program that has IO::Buffer, where a boxed pointer
# argument may be a buffer -- a struct argument is not one.
module G
  ffi_source <<~C
    typedef struct { int a, b; } P;
    int psum(P p) { return p.a + p.b; }
    P pmake(int a) { P p = { a, a * 2 }; return p; }
    int bsum(P p) { return psum(p); }
    P bmake(int a) { return pmake(a); }
  C
  ffi_struct :P, [[:a, :int], [:b, :int]]
  ffi_func :psum, [:P], :int
  ffi_func :pmake, [:int], :P
  ffi_func :bsum, [:P], :int, blocking: true
  ffi_func :bmake, [:int], :P, blocking: true
end

buf = IO::Buffer.new(8)
puts buf.size

q = G.P_new
G.P_set_a(q, 3)
G.P_set_b(q, 4)
puts G.psum(q)
puts G.bsum(q)

r = G.bmake(5)
puts G.P_get_b(r)
puts G.bsum(G.bmake(2))

begin
  G.bsum(nil)
rescue TypeError => e
  puts e.message
end
# the worker is back in the world: a blocking call after the raise still runs
puts G.bsum(G.pmake(10))
