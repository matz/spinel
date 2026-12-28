# A conversion method of a reopened Numeric, or of a module in it, with a
# default that reads self: the default runs on the object converted.
module Pairs
  def to_hash(a = self, b = to_s) = { a.class => b, extra: extra }
  def extra = 3
end

class Numeric
  include Pairs
  def half(x) = x.to_s.size / 2
  def to_int(a = self, b = half(a)) = b
  def to_f(a = to_s.size) = a.to_f
  def to_ary(a = [self, half(self)]) = a
end

class Tagged < Numeric
  def initialize(k) = @k = k
  def to_s = "tagged #{@k}"
end

n = Tagged.new(4)
p Hash(n), Hash(Tagged.new(1234567))
p Float(n), Integer(n), Integer(Tagged.new(1234567))
x, y = n
p x.to_s, y
p [0].concat(n).map(&:to_s)
p({ z: 0, **n })

def inside(o)
  a, b = o
  [Integer(o), a.to_s, b]
end
p inside(n)
