# After `o = K.allocate`, a straight line of o.instance_variable_set with
# a Symbol name sets those ivars; a statement of another kind ends it, and
# an ivar the line leaves unset reads nil
class Node
  attr_reader :value, :tag, :tag_class
  def initialize(value, tag, tag_class) = (@value, @tag, @tag_class = value, tag, tag_class)
end
class Leaf < Node; end

class Flag
  attr_reader :on, :name
  def initialize(name) = (@on = true; @name = name)
end
class Gate
  attr_reader :on, :name
  def initialize(name) = (@on = true; @name = name)
end

def build(v)
  n = Leaf.allocate
  n.instance_variable_set(:@value, v)
  n.instance_variable_set(:@tag, 2)
  n.instance_variable_set(:@tag_class, :UNIVERSAL)
  n
end

def flag(name)
  f = Flag.allocate
  f.instance_variable_set(:@name, name)
  f.instance_variable_set(:@on, false)
  f
end

def gate(name)
  g = Gate.allocate
  g.instance_variable_set(:@name, name)
  p g.on
  g.instance_variable_set(:@on, false)
  g
end

def named(name, iv)
  g = Gate.allocate
  g.instance_variable_set(iv, name)
  g
end

b = build("x")
p [b.value, b.tag, b.tag_class]
f = flag("f")
p [f.name, f.on]
g = gate("g")
p [g.name, g.on]
h = named("h", :@name)
p [h.name, h.on]
p [Node.new("z", 4, :PRIVATE).tag_class, Flag.new("n").on, Gate.new("m").on]
