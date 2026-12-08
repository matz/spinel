class X
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = X.new(n + 1)
  def ==(o) = o.is_a?(X) && n == o.n
  def eql?(o) = self == o
  def hash = n.hash
end
class MyRange < Range
end
a = Range.new(X.new(3), X.new(5))
b = MyRange.new(X.new(3), X.new(5))
c = Range.new(X.new(3), X.new(5))
p a.eql?(c), a == c, a.eql?(b), a == b, b == a, b.eql?(a), b.eql?(b)
p a.send(:eql?, b), a.send(:==, b)
