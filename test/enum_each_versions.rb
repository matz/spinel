# A method of Enumerable's walks the #each its object has when it is called: the one before a later def of it, the one
# after, and none once the class has undefined it.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
class S1 < Bag; end
class S2 < Bag; end
def pick(i) = [Bag.new(1, 2), S1.new(3, 4), S2.new(5, 6), [7, 8]][i]
K = S1.new(3, 4)
def typed = [K.map { |x| [x] }, K.to_a, K.first, K.sort_by { |x| -x }]
def try = yield rescue $!.class
def all(v)
  p try { v.map { |x| [x] } }, try { v.to_a }, try { v.first }, try { v.sort_by { |x| -x } }
  p try { v.inject { |x, y| x + y } }, try { v.any? { |x| x > 3 } }, try { v.include?(10) }
  p try { v.each_with_index { |x, i| p [x, i] }.class }
end
def go
  4.times { |i| all(pick(i)) }
  p try { typed }
end
go
class S1
  def each
    yield 10
    self
  end
end
go
class S1
  undef_method :each
end
go
