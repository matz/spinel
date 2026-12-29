# A class's def over its Enumerable or Comparable method, in a later opening: until it has run, a super in a subclass
# and an object's own method have the mixin's method behind them.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
class Sub < Bag
  def count = super
  def sort = super
  def map = super
  def include?(x) = super(x)
end
def m(v) = [v.count, v.sort, v.map { |x| x * 2 }, v.include?(3)]
p m(Sub.new(4, 3))
class Bag
  def count = :c
  def sort = :s
  def map = [:m]
  def include?(x) = :i
end
p m(Sub.new(4, 3)), m([1])
class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
class SubVer < Ver
  def <(o) = super
end
def lt(v, w) = v < w
p lt(SubVer.new(1), SubVer.new(2)), lt(1, 2)
class Ver
  def <(o) = :less
end
p lt(SubVer.new(1), SubVer.new(2)), lt(1, 2)
class Box
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
class BoxSub < Box; end
def fst(v) = v.first
o = Box.new(3, 4)
p fst(o)
def o.first = 9
p fst(o), fst(Box.new(1))
class Box
  def first = :bag
end
p fst(o), fst(Box.new(1)), fst([2])
p o.dup.first, o.first
