# spinel: not-cruby -- ffi_func and ffi_source are spinel directives CRuby does not have
# ffi_func bindings inside a module used only as a namespace, called through
# the module constant: the directives' Symbols and argument-type Arrays, and
# the constant itself, are no values of the program, so it needs no
# class-name or symbol runtime; the calls and a raise by class still work.
module Calc
  ffi_source <<~C
    int calc_mul(int a, int b) { return a * b; }
    int calc_add(int a, int b) { return a + b; }
  C
  ffi_func :calc_mul, [:int, :int], :int
  ffi_func :calc_add, [:int, :int], :int
end

sum = 0
5.times { |i| sum = Calc.calc_add(sum, Calc.calc_mul(i, i)) }
puts sum
begin
  raise ArgumentError, "too big: #{sum}" if sum > 10
rescue ArgumentError => e
  puts e.message
end
