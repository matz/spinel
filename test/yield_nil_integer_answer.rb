# A yield of a method's answer that is an Integer or nil: the block's parameter
# takes the nil.
def pick(f) = f ? 1 : nil
def y = yield(pick(false))
y { |k| p k }
y { |k| p k.nil?, [k], k.inspect, k ? :some : :none }
def two(f) = yield(pick(f), 2)
two(false) { |a, b| p [a, b] }
two(true) { |a, b| p [a, b], a + b }
def kw(f) = yield(k: pick(f))
kw(false) { |k:| p k }
def by(f, &b) = b.call(pick(f))
by(false) { |k| p k }
by(true) { |k| p k + 1 }
class A
  attr_reader :h
  def initialize; @h = {1 => nil, nil => 3}; end
  def y(f) = yield(pick(f))
  def put(f) = y(f) { |k| @h[k] = 2 }
end
a = A.new
a.put(false); a.put(true)
p a.h
def times3
  i = 0
  while i < 3
    yield pick(i == 1), i
    i += 1
  end
end
sum = 0
times3 { |v, i| sum += v ? v * i : 10 }
p sum
begin
  y { |k| p k + 1 }
rescue NoMethodError => e
  p e.name
end
# an early return's nil, one a method passes on, and an instance's method
def early(f)
  return nil unless f
  7
end
def ye(f) = yield(early(f))
ye(false) { |k| p k }
ye(true) { |k| p k + 1 }
def thru(f) = pick(f)
def yt(f) = yield(thru(f))
yt(false) { |k| p k }
class Box
  def look(i) = i > 0 ? i : nil
end
def yb(b, i) = yield(b.look(i))
yb(Box.new, 0) { |k| p k }
yb(Box.new, 3) { |k| p k * 2 }
# the block's own value is built from the parameter
def joined(f) = [1] + yield(pick(f))
p joined(false) { |x| [x] }
p joined(true) { |x| [x] }
def product(f) = yield(pick(f)) * yield(3)
p product(true) { |x| x }
p product(true) { |x| x.to_f }
