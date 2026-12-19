# A method signature that names a nested numeric table applies. The table
# type is a request the narrowing pass answers, as `Array[Foo]` is, and the
# signature's other types still pin (the whole signature was dropped).
#: (Array[Array[Float]] t, Integer n) -> Float
def total(t, n)
  s = 0.0
  n.times { |i| n.times { |j| s += t[i][j] } }
  s
end

#: (Array[Array[Integer]] t) -> Integer
def first_sum(t)
  t[0].sum
end

puts total(Array.new(2) { Array.new(2, 0.5) }, 2)
tab = Array.new(3) { |i| Array.new(2, i + 1) }
puts first_sum(tab)
puts first_sum([[1, 2], [3]])
