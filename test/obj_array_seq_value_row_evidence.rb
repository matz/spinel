# A row pushed as a sequence's value, `t << (f; x)`, is element evidence
# as `t << x` is: a table of one class's rows with another class's row
# stored later is not narrowed to the later class.
class Node
  attr_reader :id, :links
  def initialize(id) = (@id = id; @links = [])
end
class Other
  def id = 99
end
nodes = Array.new(3) { |i| Node.new(i) }
nodes.each { |node| node.links << ("x".dup; nodes[0]) }
nodes[2].links[(Object.new; 0)] = ("y".dup; Other.new)
p nodes.map { |n| n.links.map(&:id) }

class Leaf
  def id = 7
end
rows = []
3.times { |i| rows << (i.to_s; Leaf.new) }
p rows.map(&:id)
mixed = []
mixed << (:a; Leaf.new)
mixed << (:b; Other.new)
p mixed.map(&:id)
