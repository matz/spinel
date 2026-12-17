# A store whose value reads a parameter that is a box until the re-narrow
# after the fixpoint settles it (a recursive walk of tree nodes read back
# out of an Array) is asked on the settled type: a Float stored into a
# Float Array leaves the join of two subclasses pushed into another Array
# in place.
class Node
  attr_accessor :leaf, :value, :left, :right
  def initialize
    @leaf = true
    @value = 0.0
    @left = nil
    @right = nil
  end
end
class Forest
  def initialize
    @roots = []
    @vals = []
  end
  attr_reader :vals
  def walk_all
    @roots.length.times { |j| walk(@roots[j], 0) }
  end
  def walk(node, ln)
    if node.leaf
      v = node.value
      @vals << 0.0 if @vals.length <= ln
      @vals[ln] = v
      return ln + 1
    end
    ln = walk(node.left, ln)
    walk(node.right, ln)
  end
  def grow
    @roots << split(leaf(1.5), leaf(2.5))
  end
  def leaf(v)
    n = Node.new
    n.value = v
    n
  end
  def split(l, r)
    n = Node.new
    n.leaf = false
    n.left = l
    n.right = r
    n
  end
end
class Est
  def initialize(n) = @n = n
  def fit = @n * 2
end
class Reg < Est
end
class Cls < Est
end
class Team
  def initialize(k) = @k = k
  def make(i) = @k == 0 ? Reg.new(i) : Cls.new(i)
  def build(n)
    @members = []
    n.times { |i| @members << make(i) }
  end
  def total
    t = 0
    @members.each { |m| t += m.fit }
    t
  end
end
f = Forest.new
f.grow
f.walk_all
p f.vals
a = Team.new(0); a.build(3)
b = Team.new(1); b.build(2)
p a.total + b.total
