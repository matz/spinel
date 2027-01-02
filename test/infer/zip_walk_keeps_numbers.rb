def dot(a, b) = a.zip(b).sum { |x, y| x * y }
def same(a, b) = a.zip(b).count { |x, y| x == y }
p dot([1, 2], [3, 4])
p same([1, 2], [1, 4])
class Vec
  attr_reader :v
  def initialize(v) = @v = v
  def *(o) = v.zip(o.v).sum { |x, y| x * y }
end
p Vec.new([1, 2]) * Vec.new([3, 4])
def dist(a, b) = a.zip(b).sum { |x, y| d = x - y; d * d }
p dist([1, 5], [3, 1])
def tab(a, n) = Array.new(n) { |i| a.zip(a).sum { |x, y| x * y } + i }
p tab([1, 2], 2)
def avg(a, b) = a.zip(b).map { |x, y| (x + y) / 2.0 }
p avg([1, 5], [3, 1])
