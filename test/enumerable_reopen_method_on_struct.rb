# A method the program adds to Enumerable is a Struct instance's too:
# Struct has Enumerable among its ancestors.
module Enumerable
  def dbl = map { |x| x * 2 }

  def count_with
    n = 0
    each { |x| n += 1 if yield(x) }
    n
  end

  def index_with
    result = {}
    each { |elem| result[elem] = yield(elem) }
    result
  end
end

Point = Struct.new(:lat, :lng)
pt = Point.new(3, 4)
p pt.dbl
p pt.count_with { |v| v > 3 }
p pt.index_with { |v| v * 2 }
p Struct.new(:a, :b).new(3, 4).index_with { |v| v * 2 }

Pair = Struct.new(:a, :b)
p Pair.new(1, 2).dbl

# an anonymous Struct class, the receiver of its own `new`
p Struct.new(:a, :b).new(5, 6).dbl
anon = Struct.new(:a, :b).new(7, 8)
p anon.count_with { |v| v.odd? }

# a def of the block is in front of Enumerable's method
Own = Struct.new(:a) do
  def dbl = :own
end
p Own.new(1).dbl
p Own.new(1).count_with { |v| v == 1 }

class Sub < Struct.new(:a, :b)
  def total = a + b
end
s = Sub.new(1, 2)
p s.dbl
p s.total

class Child < Pair
  def z = 9
end
c = Child.new(3, 4)
p c.dbl
p c.z

Kw = Struct.new(:a, :b, keyword_init: true)
p Kw.new(a: 1, b: 2).dbl

pairs = [Pair.new(1, 2), Pair.new(3, 4)]
p pairs.map(&:dbl)
def dbl_of(v) = v.dbl
p dbl_of(Pair.new(5, 6))

# the other Enumerable classes are as before
class Bag
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
p Bag.new.dbl
p [7].dbl
p (1..2).dbl

p Pair.include?(Enumerable)
p Pair.ancestors.take(3)
p Pair.instance_methods(false).sort
p Pair.new(1, 2).respond_to?(:dbl)
