class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ = V.new(@n + 1)
  def <=>(o) = @n <=> o.n
  def inspect = "V#{@n}"
end
class Bag; def first(*a) = :bag; end
r = (V.new(1)..V.new(3))
e = [r, Bag.new].map { |x| x }[0]
p e.first(1), e.first(2), e.first
p e.first(0), e.first(10)
x = [(V.new(1)...V.new(3)), Bag.new].map { |y| y }[0]
p x.first(5)
p [r, Bag.new].map { |y| y }[1].first(2)
