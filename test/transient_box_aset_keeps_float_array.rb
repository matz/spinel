# A value boxed only while inference settles does not widen the Array it is
# stored into. walk's `node` is bound from `@roots[0]` while @roots is still
# the general Array (it is handed to Store#add_draw, so the object Arrays
# narrow it only after the fixpoint): `node` reads boxed until the re-narrow
# binds it again as a Node, and `v = node.value` with it. A store of v into
# @pr through the local `pr` widened @pr to the general Array for good,
# though v is a Float once the types settle. @pr stays an Array of Floats.

class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
end

class Store
  def initialize = (@val = Array.new(0, 0.0))
  def add_draw(roots) = (@val << roots[0].value; 0)
  def total = @val.sum
end

class Forest
  def initialize(m)
    @pr = Array.new(2, 0.0)
    @roots = []
    i = 0
    while i < m
      @roots << Node.new
      i += 1
    end
  end

  def snapshot_into(store) = store.add_draw(@roots)
  def run = walk(@roots[0])

  def walk(node)
    pr = @pr
    v = node.value
    pr[0] = v
    pr
  end
end

f = Forest.new(2)
f.run
p f.run
s = Store.new
f.snapshot_into(s)
p s.total
