class Node
  def initialize(v) = @v = v
  def children = [@v, 2]
  alias to_a children
  alias parts to_a
  def name_of = __method__
  alias label name_of
  alias tag label
  def each_part(&b) = children.each(&b)
  alias each_child each_part
  alias each_item each_child
end
class Fwd < Node
  def to_a = [9]
  def label = :fwd
  def each_child = yield(0)
end
class Other < Node
  def to_a = super + [3]
end
f = Fwd.new(1)
p f.parts
p f.to_a
p f.children
p f.tag
p f.label
f.each_item { |x| p x }
f.each_child { |x| p x }
o = Other.new(5)
p o.parts
p o.to_a
p Node.new(7).parts
p Node.instance_method(:parts).name
