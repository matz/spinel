# A method_missing that hands its block on as a value becomes a function of
# its own, where every call packs its rest as a boxed Array: a call made by
# the dispatch of `v > 1` or `q[1]` on a block parameter that may hold one of
# its objects lays an Integer there, which typed the rest an Integer Array
# the calls did not pack.
class D
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
end
a = D.new([3, 1, 2])
r = D.new(1..4)
h = D.new({ a: 1, b: 2 })
[a, r].each do |x|
  p x.select { |v| v > 1 }
end
p h.sort { |p, q| q[1] <=> p[1] }
p h.max_by { |k, v| v }
p a.first(2)
p a.sort { |p, q| q <=> p }
