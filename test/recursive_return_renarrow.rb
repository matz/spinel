# A self-recursive method whose result is built from its own recursive
# calls' elements kept a boxed return once it had seen one. Its argument
# came from an Array still general when the parameter first bound (here
# @roots, which narrows to Array[Node] only after it is passed to
# TreeStore#add_draw): the parameter bound boxed, the return followed, and
# the re-narrow re-bound the parameter but not the return, because the
# recursive arm (`[ls[0] + rs[0], ...]`) kept feeding it its own boxed
# value. Every sum computed from it boxed as well.
class Node
  attr_accessor :leaf, :value, :left, :right, :feature
  def initialize(v)
    @leaf = true
    @value = v
    @left = nil
    @right = nil
    @feature = 0
  end

  def split(l, r)
    @leaf = false
    @left = l
    @right = r
    self
  end
end

class TreeStore
  def initialize(m)
    @m = m
    @value = []
  end

  def add_draw(roots)
    @m.times { |j| add_node(roots[j]) }
    roots.length
  end

  def add_node(node)
    @value << node.value
    if !node.leaf
      add_node(node.left)
      add_node(node.right)
    end
    @value.length
  end

  def total = @value.sum
end

class Grower
  def self.leaf_stats(node)
    if node.leaf
      [node.value * node.value, 1.0]
    else
      ls = leaf_stats(node.left)
      rs = leaf_stats(node.right)
      [ls[0] + rs[0], ls[1] + rs[1]]
    end
  end

  def self.leaf_pair(node)
    if node.leaf
      [node.value, 2.0]
    else
      ls = leaf_pair(node.left)
      [ls[0], ls[1]]
    end
  end

  def self.depth_count(node)
    if node.leaf
      [1, 1]
    else
      l = depth_count(node.left)
      r = depth_count(node.right)
      [[l[0], r[0]].max + 1, l[1] + r[1]]
    end
  end
end

class Forest
  def initialize(m)
    @m = m
    @roots = []
    m.times { |j| @roots << Node.new(0.5 * j).split(Node.new(0.25), Node.new(-0.75 * j).split(Node.new(1.5), Node.new(j * 1.0))) }
  end

  def snapshot_into(store) = store.add_draw(@roots)

  def leaf_stats_all
    sumsq = 0.0
    nl = 0.0
    @m.times do |j|
      st = Grower.leaf_stats(@roots[j])
      sumsq += st[0]
      nl += st[1]
    end
    [sumsq, nl]
  end

  def draw_leaf_variance(prior)
    st = leaf_stats_all
    shape = prior / 2.0 + st[1] / 2.0
    scale = prior / 2.0 + 0.5 * st[0]
    scale / shape
  end

  def first_pair = Grower.leaf_pair(@roots[1])
  def shape_of(j) = Grower.depth_count(@roots[j])
end

f = Forest.new(3)
p f.draw_leaf_variance(1.0)
p f.first_pair
p f.shape_of(2)
s = TreeStore.new(3)
p f.snapshot_into(s)
p s.total
