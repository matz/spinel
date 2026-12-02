# A local that holds its nil (an Integer or Float parameter with a nil-able
# write) assigned an unresolved call's value inside an expression: the dead
# `Array === x and x = x.first` arm of ruby/json's assert_equal_float put an
# sp_float into the sp_ofloat slot and the C did not compile.
def f(expected, actual, delta = 1e-2)
  Array === expected and expected = expected.first
  Array === actual and actual = actual.first
  p((expected - actual).abs <= delta)
end
f 3.141, 3.141, 1E-3
def g(n, k = 2)
  String === n and n = n.size
  p n + k
end
g 5
def h(x, d = 0.5)
  x = x.first if Array === x
  p x + d
end
h 1.5
