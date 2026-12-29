# to_set and the like on a value that may be an object with a def of its own: the def answers from its time on.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
def m(v) = v.to_set
def b(v) = v.to_set { |x| x * 2 }
def a(v) = v.to_a
def e(v) = v.entries
def s(v) = v.sort
def h(v) = v.to_h { |x| [x, 1] }
o = Bag.new(1)
[o, [1, 2], 1..2].each { |v| p m(v), b(v), a(v), e(v), s(v), h(v) }
def o.to_set = :own
def o.to_a = :a
def o.entries = :e
def o.sort = :s
def o.to_h = :h
[o, o.dup, [1, 2], 1..2, Bag.new(4)].each { |v| p m(v), b(v), a(v), e(v), s(v), h(v) }
