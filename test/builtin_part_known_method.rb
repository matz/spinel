# The converse of builtin_part_unknown_method: a name the program gives a
# builtin value (by reopening its class, or a module it includes) is
# answered there, and what it answers or keeps is read back with its own
# class.
class Leaf
  def depth = "leaf"
end
class Node
  def depth = 1
end
class Fit
  def initialize(m) = @m = m
  def model = @m
  def keep(x) = @m = x
end
$kept = []
module Modelled
  def model = Leaf.new
  def keep(x) = $kept << x
end
class String
  include Modelled
end
class Integer
  def model = Leaf.new
end
def pick(h, k) = h[k]
h = { 1 => Fit.new(Node.new), 2 => "s", 3 => 7 }
[1, 2, 3].each { |k| p pick(h, k).model.depth }
pick(h, 1).keep(Leaf.new)
pick(h, 2).keep(Node.new)
p pick(h, 1).model.depth, $kept.map(&:depth)
module Named
  extend self
  def model = Leaf.new
end
y = ARGV.empty? ? Named : Fit.new(Node.new)
p y.model.depth
Pair = Struct.new(:model)
z = ARGV.empty? ? Pair.new(Leaf.new) : Fit.new(Node.new)
p z.model.depth
