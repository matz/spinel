# Range#eql? compares the ends by their eql?, not their ==: an object whose
# class defines <=> but not eql? is eql? only to itself.
class X
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
class Y < X
  def eql?(o) = o.is_a?(Y) && n == o.n
  def hash = n.hash
end
class MyRange < Range
end
x3 = X.new(3)
x5 = X.new(5)
a = Range.new(X.new(3), X.new(5))
b = MyRange.new(X.new(3), X.new(5))
c = Range.new(X.new(3), X.new(5))
p a.eql?(c), a == c, a.eql?(b), a == b, b.eql?(a), b == a
p Range.new(x3, x5).eql?(Range.new(x3, x5))
p Range.new(x3, x5).eql?(MyRange.new(x3, x5)), MyRange.new(x3, x5).eql?(Range.new(x3, x5))
p Range.new(Y.new(1), Y.new(2)).eql?(Range.new(Y.new(1), Y.new(2)))
p Range.new(Y.new(1), Y.new(2)).eql?(Range.new(Y.new(1), Y.new(2), true))
