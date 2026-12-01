# spinel: not-cruby -- ffi_func and ffi_source are spinel directives CRuby does not have
# A namespace module of ffi_func bindings beside an Integer Array: the module
# is never instantiated and holds no state, so no boxed value can be unboxed
# into it and the program keeps no class machinery for it.
module Calc
  ffi_source <<~C
    int calc_twice(int a) { return a * 2; }
  C
  ffi_func :calc_twice, [:int], :int
end

a = [3, 1, 2]
p a.sort
puts a.map { |x| Calc.calc_twice(x) }.sum
