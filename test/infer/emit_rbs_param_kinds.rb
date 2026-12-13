# --emit-rbs writes each parameter in its RBS kind: an optional one as ?T,
# a rest as *T, a keyword as name: T (?name: T with a default), a keyword
# rest as **T, and a block the method yields to or takes as ?{ }.
class K
  def g(a, b = 2, *r, k:, j: "s", **o, &blk) = a + b + k
  def h = yield(1)
  def lead(x = 1, y) = x + y
end
k = K.new
p k.g(1, k: 2)
p k.g(1, 2, 3, k: 4, j: "t", z: 5) { 0 }
p k.h { |i| i + 1 }
p k.lead(5)
p k.lead(1, 2)
