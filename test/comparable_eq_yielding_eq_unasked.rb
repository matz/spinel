# spinel: share
# A == that yields, with a class below it that answers == by Comparable's, where
# nothing compares an object by the superclass's ==. A Struct or a Data compares
# the object it holds with itself, which is equal without a call: with no block
# to give, the == would raise.
class Node
  attr_reader :n
  def initialize(n) = @n = n
  def ==(x) = yield(x)
end

class Leaf < Node
  include Comparable
  def <=>(x) = @n <=> x.n
end

# a compare that no class below its object answers by <=>, and one of objects
# that are no Node
class Twig < Node
end

class Shape
  def same(x) = self == x
end

class Square < Shape
  include Comparable
  def <=>(x) = 0
end

p Twig.new(1).==(3) { |x| x.odd? }, Square.new.same(1), Shape.new.same(1)

Held = Struct.new(:node)
Fixed = Data.define(:node)

node = Node.new(1)
p Held.new(node) == Held.new(node), Fixed.new(node: node) == Fixed.new(node: node)
p Held.new(Leaf.new(1)) == Held.new(Leaf.new(1)), Held.new(Leaf.new(1)) == Held.new(Leaf.new(2))
p 1 <=> node, (1..3) === node
