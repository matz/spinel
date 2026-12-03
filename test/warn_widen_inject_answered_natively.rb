# `a.inject(init) { }` on a Float Array is answered by the native walk:
# Enumerable#inject's own Ruby body (builtins/enumerable.rb) has no function
# and no call site splices it, so --warn-widen names none of its slots
# (the Makefile's infer-test compiles this with --warn-widen).
#: (Array[Float] a) -> Float
def total(a) = a.inject(0.0) { |s, x| s + x }
p total([1.5, 2.5, 4.0])
