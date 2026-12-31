# A method that only calls its declared block, or hands it on, and calls itself on another object of its class.
class Tree
  include Enumerable
  attr_reader :value, :left, :right

  def initialize(value, left = nil, right = nil)
    @value = value
    @left = left
    @right = right
  end

  def each(&b)
    left&.each(&b)
    b.(value)
    right&.each(&b)
  end

  def fold(&b) = b.(value, left&.fold(&b), right&.fold(&b))

  def total(&b)
    x = b.call(value)
    y = left ? left.total(&b) : 0
    x + y
  end
end

t = Tree.new(4, Tree.new(2, Tree.new(1), Tree.new(3)), Tree.new(6))
t.each { |x| p x }
p t.to_a, t.sum, t.minmax, t.sort_by { -_1 }.first
p t.partition(&:even?), t.each_slice(2).to_a, t.chunk_while { |a, b| b == a + 1 }.to_a
p t.lazy.map { _1 * 2 }.first(2), t.each_with_index.to_a.last, t.each_entry.next

# the block's value, of a kind of its own at each call
p t.fold { |v, l, r| v + (l || 0) + (r || 0) }
p t.fold { |v, l, r| [l, v, r].compact }
p t.fold { |v, l, r| "(#{l}#{v}#{r})" }
p t.total { |v| v * 10 }, t.total { 1.5 }

# break, next and return leave the block
p t.each { |x| break x * 7 if x == 3 }
def first_over(tree, n) = tree.each { |x| return x if x > n }
p first_over(t, 2)
seen = []
t.each { |x| next if x.odd?; seen << x }
p seen

# a Struct
Node = Struct.new(:val, :left, :right) do
  def insert(v)
    side = v < val ? :left : :right
    self[side] ? self[side].insert(v) : self[side] = Node.new(v)
    self
  end

  def walk(&b) = (left&.walk(&b); b.(val); right&.walk(&b))
end
n = [5, 2, 8, 1].each_with_object(Node.new(4)) { |v, acc| acc.insert(v) }
n.walk { |x| print x, " " }
puts
p n.walk { }

# each with a yield: what it answers is nil, or what a return or a subclass's method gives
class Heap
  include Enumerable
  attr_reader :v, :l, :r
  def initialize(v, l = nil, r = nil) = (@v, @l, @r = v, l, r)

  def each(&b)
    l&.each(&b)
    yield v
    r&.each(&b)
  end

  def until_big(&b)
    return :big if v > 2
    b.(v)
    r&.until_big(&b)
  end
end

class Leaf < Heap
  def each = (yield v; :leaf)
end

h = Heap.new(2, Heap.new(1), Heap.new(3))
p h.partition(&:even?), h.minmax, h.each { }
p Heap.new(2, nil, Leaf.new(5)).each { |x| p x }
p h.until_big { |x| p x }, h.l.until_big { |x| p x }
