# A loop that calls a method of the program keeps its arrays' headers when
# the method only reads and computes (a quiet callee): `sq` and `leaf`
# compile to plain calls inside the cached loop, with no refresh after them.
#: (Float x) -> Float
def sq(x) = x * x

#: (Array[Float] logt, Integer c, Float s) -> Float
def leaf(logt, c, s)
  -0.5 * logt[c] + s * s / (c + 1.0)
end

#: (Array[Float] a, Array[Float] b, Integer n) -> Float
def fill(a, b, n)
  s = 0.0
  n.times { |i| b[i] = sq(a[i]); s += b[i] }
  s
end

#: (Array[Float] logt, Array[Float] hs, Array[Integer] hc) -> Float
def best(logt, hs, hc)
  b = -1.0e300
  i = 0
  while i < hc.size
    v = leaf(logt, hc[i], hs[i])
    b = v if v > b
    i += 1
  end
  b
end

a = Array.new(8) { |i| i * 0.5 }
b = Array.new(8, 0.0)
p fill(a, b, 8)
p b
logt = Array.new(10) { |i| Math.log(1.0 + i) }
p best(logt, [0.5, 1.5, 2.5], [1, 4, 9])
