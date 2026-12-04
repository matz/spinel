# A method's return that went boxed only because its parameter was boxed
# while the fixpoint ran is reset with the parameter by the re-narrow.
# `node` is read off @roots, an Array that narrows to Node only after the
# fixpoint, so `draw`'s `mean` and its return were boxed then. Without the
# reset the return stayed boxed, `leaf.value = mu` boxed Node#value, and
# that boxed `mean` again on the next round. `@fit` is pinned, and
# --strict-rbs refused the boxed Array built from `mu`.
class Node
  attr_accessor :value
  def initialize = (@value = 0.0)
end

class Rng
  def draw(mean, sd) = mean + sd * 0.5
end

class Store
  def initialize = (@val = Array.new(0, 0.0))
  def add_draw(roots) = (@val << roots[0].value; 0)
  def total = @val.sum
end

class Forest
  # @rbs @fit: Array[Float]

  def initialize(m)
    @rng = Rng.new
    @fit = Array.new(0, 0.0)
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
    mu = @rng.draw(node.value, 1.0)
    fit = Array.new(2, 0.0)
    fit[0] = 1.0 - mu
    @fit = fit
    leaf = Node.new
    leaf.value = mu
    @roots << leaf
    mu
  end
end

f = Forest.new(2)
p f.run
s = Store.new
f.snapshot_into(s)
p s.total
