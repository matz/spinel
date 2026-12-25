# A block, a parallel assignment and flatten take the to_ary of an object that answers it by method_missing
class D1 < BasicObject
  def initialize(a) = @a = a
  def method_missing(n, *x, &b) = @a.__send__(n, *x, &b)
  def respond_to_missing?(n, p = false) = @a.respond_to?(n, p)
end
class D2 < BasicObject
  def initialize(a) = @a = a
  def method_missing(n, *x, &b) = @a.__send__(n, *x, &b)
end
class D3
  def initialize(a) = @a = a
  def method_missing(n, *x, &b) = @a.respond_to?(n) ? @a.__send__(n, *x, &b) : super
  def respond_to_missing?(n, p = false) = @a.respond_to?(n, p)
end
class D4
  def method_missing(n, *x) = n == :to_ary ? [7, 8] : super
end
[D1, D2, D3].each do |k|
  o = k.new([1, 2])
  a, b = o
  p a.equal?(1), b
  [o].each { |c, d| p c == 1, d }
  proc { |c, d| p c == 1, d }.call(o)
  def y(o) = yield(o)
  y(o) { |c, (d, e)| p c == 1, d }
  p [[0], [o]].flatten(1).size
  *c, d = o
  p d
end
a, b = D4.new
p a.class, b
[[D4.new]].each { |((x, y))| p y }
p [1, *D3.new([2])]
