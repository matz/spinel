# A mixed array keeps the receiver boxed. The Integer method can yield
# a machine Integer or a Bignum to the same block.
class Integer
  def yl(a) = yield(self + a)
  def bk(a, &blk) = blk.call(self + a)
  def maybe(a) = block_given? ? yield(self + a) : a
  def scale(a, k: 2) = yield(self + a * k)
  def tag(s) = "#{s}#{self}"
  def via(s) = yield(tag(s), tag(s).size)
  def steps(depth)
    yield self
    (self / 2).steps(depth - 1) { |v| yield v } if depth > 0
  end
  def each = (yield 1; yield self; self)
end
class Box
  def initialize(v) = @v = v
  def each = (yield @v; self)
end

big = 2**70
x = [big, 5, nil][ARGV.size]
p x.yl(1) { |v| v + 1 }, x.bk(1) { |v| v + 1 }
p x.maybe(1), x.maybe(1) { |v| v - 1 }
triple = proc { |v| v * 3 }
p x.yl(1, &triple), x.bk(1, &triple), x.yl(1, &:to_s)
p x.via("n") { |s, n| [s, n] }
seen = []
x.steps(2) { |v| seen << v }
p seen
[big, 7, Box.new("obj")].each { |m| m.each { |v| p v } }

calls = 0
p x.yl(calls += 1) { |v| [v, calls] }
p x.yl(calls += 1) { |v| break v }
p x.scale(calls += 1, k: 3) { |v| v }
p calls

# a splat call and a block call of reopened methods in one program
class Integer
  def added(*a) = self + a.sum
  def yielded(k) = yield(self, k)
end
[1, 2**70].each do |x|
  extra = [2, 3]
  p x.added(*extra), x.yielded(4) { |n, k| n + k }
end

# a computed default of an omitted parameter calls a method on an earlier one
class Integer
  def plus(n) = self + n
  def with_sum(a, b = plus(a)) = yield(b)
end
w = [5, nil][ARGV.size]
p w.with_sum(3) { |v| v }, w.with_sum(3, 9) { |v| v }
