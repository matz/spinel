# spinel: not-cruby -- the spinel-native FFI DSL; the .expected is authored
# An ffi_func is its module's singleton method: `M.name(...)` reaches the C
# function even when every module also answers the name with a builtin
# method (Object#dup, Object#send, Module#name). The builtin answered first:
# `LibC.dup(1)` raised "wrong number of arguments (given 1, expected 0)
# (ArgumentError)", `M.send(1, 2)` raised "1 is not a symbol nor a string
# (TypeError)", and a function of no arguments was never called (`M.name`
# and `M.to_s` answered the module's name, "M").
module LibC
  ffi_func :dup, [:int], :int
  ffi_func :close, [:int], :int
end

module M
  ffi_source <<~C
    #include <string.h>
    int hash(void) { return 42; }
    int freeze(int x) { return x + 1; }
    const char *sp_test_name(void) { return "from C"; }
    int sp_test_add(int x, int y) { return x + y; }
    int sp_test_eq(const char *a, const char *b) { return strcmp(a, b) == 0; }
    double sp_test_half(double x) { return x / 2; }
  C
  ffi_func :hash, [], :int
  ffi_func :freeze, [:int], :int
  attach_function :name, :sp_test_name, [], :str
  attach_function :to_s, :sp_test_name, [], :str
  attach_function :inspect, :sp_test_add, [:int, :int], :int
  attach_function :clone, :sp_test_add, [:int, :int], :int
  attach_function :itself, :sp_test_add, [:int, :int], :int
  attach_function :is_a?, :sp_test_eq, [:str, :str], :bool
  attach_function :eql?, :sp_test_eq, [:str, :str], :bool
  attach_function :instance_of?, :sp_test_half, [:double], :double
  attach_function :object_id, :sp_test_half, [:double], :double
  attach_function :ancestors, :sp_test_add, [:int, :int], :int
  attach_function :send, :sp_test_add, [:int, :int], :int
  attach_function :const_get, :sp_test_add, [:int, :int], :int
  attach_function :class, :hash, [], :int
end

fd = LibC.dup(1)
puts fd > 2
puts LibC.close(fd)

puts M.hash
puts M.hash + 1
puts M.freeze(1)
puts M.name
puts M.name.length
puts M.to_s
puts "#{M.to_s}!"
s = M.name
s << "?"
puts s
puts M.inspect(1, 2)
puts M.clone(3, 4)
puts M.itself(5, 6)
puts M.is_a?("a", "a")
puts M.is_a?("a", "b")
puts M.eql?("x", "x")
puts M.instance_of?(3.0)
puts M.object_id(5.0)
puts M.ancestors(7, 8)
puts M.send(9, 10)
n = 11
puts M.send(n, n + 1)
puts M.const_get(13, 14)
puts M.class

def twice(n) = M.freeze(M.freeze(n))
puts twice(10)

a = [1, 2, 3].map { |i| M.clone(i, M.hash) }
p a
x = M.is_a?("p", "q") ? M.inspect(1, 1) : M.itself(2, 2)
puts x
M.freeze(0)
puts "done"
