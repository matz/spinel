# An object that forwards with method_missing, beside a class with a map of its own
# on one receiver: the forwarded call answered [] or raised.
class Own
  extend Enumerable
  def self.each
    yield 7
    yield 8
  end
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end
[Own, Fwd.new([1, 2]), [3, 4], Fwd.new(Own), { a: 1 }].each { |t| p t.map { |x| [x] } }
[Own, Fwd.new([1, 2]), [3, 4], Fwd.new(Own)].each { |t| p t.select { |x| x > 1 } }
[Own, Fwd.new([1, 2]), [3, 4], Fwd.new(Own)].each { |t| t.each_with_index { |x, i| p [x, i] } }
class K
  def self.map = [yield(1), yield(2)]
  def self.zork = yield(5)
end
class Fwd2
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end
class Mm
  def method_missing(m, *a) = block_given? ? [m, a, yield(3)] : [m, a]
  def respond_to_missing?(m, p = false) = true
end
[K, Fwd2.new([1, 2]), [3, 4], Fwd2.new(K), Mm.new].each { |t| p t.map { |x| x * 2 } }
def go(t, &b) = t.map(&b)
[K, Fwd2.new([1, 2]), [3, 4], Fwd2.new(K), Mm.new].each { |t| p go(t) { |x| x * 2 } }
r = [K, Fwd2.new([1, 2]), Mm.new].map { |t| t.map { |x| break x + 100 } }
p r

# ... and inside the block of another such call, which is written once for each side
both = [Own, Fwd.new([1, 2]), [3, 4], Fwd.new(Own)]
both.each { |t| t.each_with_index { |x, i| both.each { |u| p [i, u.count { |y| y > 1 }, u.map { |y| [x, y] }] } } }
both.each { |t| t.map { |x| both.each { |u| p u.map { |y| y } } } }
both.each { |t| t.each_with_index { |x, i| both.each { |u| p u.each_with_index.map { |y, j| [i, j] } } } }
