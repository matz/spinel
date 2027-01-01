# a.zip(b).sum { |x, y| } and its like walk two Arrays of numbers by index, with no array of pairs
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
def dot(a, b) = a.zip(b).sum { |x, y| x * y }
t { dot([1, 2], [3, 4]) }
t { dot([1, 2, 3], [3, 4]) }
t { dot([1, 2], [3, 4, 5]) }
t { dot([], []) }
def late(a, b) = a.zip(b).map { |x, y| x == y }
t { late([1, 2], [1, 3]) }
t { late({ 1 => 2 }, [[1, 2]]) }
t { late(1..2, [1, 3]) }
def obj(a, b) = a.zip(b).sum { |x, y| x + y }
t { obj([1, 2], [1.5, 3.5]) }
t { obj([1, 2], [3r, 4r]) }
def flt(a, b) = a.zip(b).sum(&nil) rescue "err"
def fsum(a, b) = a.zip(b).sum { |x, y| x * y }
t { fsum([0.1, 0.2, 0.3], [3.0, 2.0, 1.0]) }
t { fsum([0.1] * 10, [1.0] * 10) }
def pad(a, b) = a.zip(b).count { |x, y| y == nil || x > y }
t { pad([5, 1, 9], [1, 2]) }
def iff(a, b, k) = a.zip(b).map { |x, y| if x > k then x - y else (y - x).abs end }
t { iff([5, 1, 9], [1, 2, 3], 4) }
def nl(a, b) = a.zip(b).sum { |x, y| x + y }
t { nl(nil, [1]) }
t { nl([1, 2], [1, 2]) }
def nb(a, b) = a.zip(b).any? { |x, y| x == y }
t { nb([1], nil) }
t { nb([1], [1]) }
def outer
  x = 100
  r = [1, 2].zip([3, 4]).map { |x, y| x = x + 1; x * y }
  s = 0
  q = [1, 2].zip([3, 4]).all? { |a, b| s += a * b; s < 5 }
  [x, r, s, q]
end
t { outer }
def order
  (print "a"; [1]).zip((print "b"; [2])).sum { |x, y| x + y }
end
t { order }
def z1 = [1, 2, 3].zip([1, 0, 1]).map { |x, y| x / y }
t { z1 }
def z2 = [[1, 2], [3, 4]].sum { |r| r.zip([5, 6]).sum { |x, y| x * y } }
t { z2 }
def z3 = [1, 2].zip([3, 4]).filter_map { |x, y| x * y if x > 1 }
t { z3 }
def z4 = [1, 2].zip([3, 4]).none? { |x, y| x > y }
t { z4 }
def z5 = [1, 2].zip([3, 1]).one? { |x, y| x > y }
t { z5 }
def z6 = [1, nil, 3].zip([3, 4, 5]).sum { |x, y| x * y }
t { z6 }

def z7 = [1, 2].zip([3.5, 4]).sum { |x, y| x * y }
t { z7 }
def z8 = [1.5, 2.0].zip([2, 3]).map { |x, y| x ** y }
t { z8 }
def z9 = [0.1, 0.2, 0.3, 1e16, -1e16].zip([1.0, 1.0, 1.0, 1.0, 1.0]).sum { |x, y| x * y }
t { z9 }
def z10 = [0.0 / 0, 1.0].zip([1.0, 1.0]).count { |x, y| x == y }
t { z10 }
def z11 = [1.0].zip([]).sum { |x, y| x * y }
t { z11 }
def z12 = [1.0].zip([]).sum { |x, y| y * x }
t { z12 }
def z13 = [3, 4].zip([1]).sum { |x, y| -x + (y || 9) }
t { z13 }
def z14 = [3, 4].zip([1]).sum { |x, y| x }
t { z14 }
def z15 = [3, 4].zip([1]).map { |x, y| }
t { z15 }
def z16 = [3, 4].zip([1]).map { |x, y| y }
t { z16 }
def z17 = [3, 4].zip([1]).sum { |x, y| x << y }
t { z17 }
def z18 = [3, 4].zip([1], [2]).sum { |x, y| x }
t { z18 }
def z19 = [3, 4].zip.sum { |x, y| x }
t { z19 }
def z20 = [3, 4].zip([1, 2]).sum(10) { |x, y| x * y }
t { z20 }
def z21 = [3, 4].zip([1, 2]).sum { |x, y, z| x * y }
t { z21 }
def z22 = [3, 4].zip([1, 2]).sum { |x, (y, z)| x * y }
t { z22 }
def z23 = [3, 4].zip([1, 2]).sum { |x, *y| x }
t { z23 }
def z24 = [3, 4].zip([1, 2]).sum { _1 * _2 }
t { z24 }
def z25 = [3, 4].zip([1, 2]).lazy.map { |x, y| x * y }.to_a
t { z25 }

def dist(a, b) = a.zip(b).sum { |x, y| d = x - y; d * d }
def avg(a, b) = a.zip(b).map { |x, y| (x + y) / 2.0 }
def tab(a, n) = Array.new(n) { |i| a.zip(a).sum { |x, y| x * y } + i }
def mul(a, b) = a.map { |r| b.map { |c| r.zip(c).sum { |x, y| x * y } } }
t { dist([1, 5], [3, 1]) }
t { dist([1, 5], [3]) }
t { dist([1.5, 5.0], [3, 1]) }
t { avg([1, 5], [3, 1]) }
t { tab([1, 2], 2) }
t { mul([[1, 2], [3, 4]], [[1, 3], [2, 4]]) }

# an argument that is nil has no each, whether or not the block reads its value; asked where there is a row to fill
def unread(k) = [1].zip([2][k..]).map { |x, y| x }
t { unread(0) }
t { unread(9) }
def read(k) = [1].zip([2][k..]).map { |x, y| x * y }
t { read(9) }
def no_row(k) = [1][1..].zip([2][k..]).map { |x, y| x }
t { no_row(9) }
def both_nil(k) = [1][k..].zip([2][k..]).map { |x, y| x }
t { both_nil(9) }
def ones(k) = [1].zip([2].first(1)[k, 1]).sum { |x, y| 1 }
t { ones(5) }
class Pair
  def initialize = @a = [1, 2]
  def set = (@b = [1]; self)
  def go = @a.zip(@b).count { |x, y| x > 1 }
end
t { Pair.new.go }
t { Pair.new.set.go }
