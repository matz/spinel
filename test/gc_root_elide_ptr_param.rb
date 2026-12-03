# A method whose body cannot collect builds no GC frame for its Array
# parameter (`weight`). One that allocates after its last mention of the
# parameter keeps the root: the C call takes the parameter before the
# allocating argument runs, so its value is live across that (`at`).
#: (Array[Float] t, Integer c) -> Float
def weight(t, c) = -0.5 * t[c] + c / 2.0

#: (Array[Integer] a, Integer n) -> Integer
def at(a, n) = a[n.to_s.size]

t = Array.new(6) { |i| i * 1.5 }
s = 0.0
6.times { |i| s += weight(t, i) }
p s
p at([5, 6, 7, 8], 123)
GC.start
p at(Array.new(4) { |i| i * 10 }, 7)
