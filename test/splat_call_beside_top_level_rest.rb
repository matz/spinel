# A top-level def with a rest is Object's, behind Enumerable's and Array's method of the name.
class Bag
  include Enumerable
  def each = (yield 4; yield 5; self)
end
def first(*x) = [:top, x]
def take(*x) = [:top, x]
def zip(*x) = [:top, x]

def go(t, *a) = t.first(*a)
def tk(t, *a) = t.take(*a)
def zp(t, *a) = t.zip(*a)
def bare(*a) = first(*a)
def slf(*a) = self.first(*a)

[Bag.new, [4, 5]].each { |t| p go(t), go(t, 1), tk(t, 1), zp(t, [1, 2]) }
p go(Bag.new, 2)
p bare(1, 2), slf(3), first
