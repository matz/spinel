# A def on an object of a name its class has from Enumerable, or of its #each, is the object's alone, from the def on.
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
def m(v) = v.map { |x| [x] }
def s(v) = v.select { |x| x > 0 }
o = S1.new(3, 4)
b = Bag.new(9, 8)
p m(o), m(b), s(o), s(b), o.map { |x| x }
def o.map = ["o", yield(1)]
def b.each = yield(77)
p m(o), m(b), s(o), s(b), m(S1.new(1)), m(Bag.new(2)), m([5])
p o.map { |x| x }, b.map { |x| x }, b.to_a, b.sort_by { |x| x }, b.include?(77)
def f(v) = v.first(1)
q = S1.new(3, 4)
def q.first(n) = [:q, n]
p f(q), f(S1.new(1)), f([2])
class S1
  def first(n) = [:s, n]
end
p f(q), f(S1.new(1)), f([2])
