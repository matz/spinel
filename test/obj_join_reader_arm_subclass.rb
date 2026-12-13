# The same through attr_reader arms: each class's reader answers an object
# of a different class below the joined one.
class Node
  def initialize(n) = @n = n
  def name = "node#{@n}"
end
class Leaf < Node
  attr_reader :kid
  def initialize(n) = (super; @kid = Twig.new(n + 1))
  def name = "leaf#{@n}"
end
class Twig < Node
  attr_reader :kid
  def initialize(n) = (super; @kid = Node.new(n + 1))
  def name = "twig#{@n}"
end
def pick(i) = [Leaf, Twig][i % 2].new(i)
def other(i) = i.odd? ? Leaf.new(i) : Twig.new(i)
puts other(1).name
[0, 1].each do |i|
  c = pick(i).kid
  puts c.name
end
