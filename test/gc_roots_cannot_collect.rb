# spinel: gc-stress
# spinel: int64
# Methods that cannot collect (field reads and writes, scalar arithmetic,
# calls of such methods) are called with their operands unrooted, and keep
# no roots of their own; a raise out of one still lands where it should.
class Node
  attr_accessor :key, :left, :right, :red, :label
  def initialize(key)
    @key = key
    @left = nil
    @right = nil
    @red = true
    @label = "n#{key}"
  end
end

class Tree
  def initialize
    @root = nil
  end

  def red?(node)
    return false if node.nil?
    node.red
  end

  def rotate_left(h)
    x = h.right
    h.right = x.left
    x.left = h
    x.red = h.red
    h.red = true
    x
  end

  def rotate_right(h)
    x = h.left
    h.left = x.right
    x.right = h
    x.red = h.red
    h.red = true
    x
  end

  def flip(h)
    h.red = !h.red
    h.left.red = !h.left.red
    h.right.red = !h.right.red
  end

  def insert(key)
    @root = put(@root, key)
    @root.red = false
  end

  def put(h, key)
    return Node.new(key) if h.nil?
    if key < h.key
      h.left = put(h.left, key)
    elsif key > h.key
      h.right = put(h.right, key)
    end
    h = rotate_left(h) if red?(h.right) && !red?(h.left)
    h = rotate_right(h) if red?(h.left) && red?(h.left.left)
    flip(h) if red?(h.left) && red?(h.right)
    h
  end

  def size(h = @root)
    return 0 if h.nil?
    1 + size(h.left) + size(h.right)
  end

  def labels(h = @root, out = [])
    return out if h.nil?
    labels(h.left, out)
    out << h.label
    labels(h.right, out)
  end

  def root
    @root
  end
end

class Vec
  attr_reader :x, :y
  def initialize(x, y)
    @x = x
    @y = y
  end

  def dot(o)
    @x * o.x + @y * o.y
  end

  def scaled(k)
    Vec.new(@x * k, @y * k)
  end
end

t = Tree.new
seed = 7
200.times do
  seed = (seed * 1103515245 + 12345) % 2147483648
  t.insert(seed % 1000)
end
p t.size
p t.labels.first(5)

# a fresh object beside a call that cannot collect, in one argument list
a = Vec.new(1.5, 2.0)
pairs = []
10.times do |i|
  b = Vec.new(i * 0.5, i * 0.25)
  pairs << [b.scaled(2), a.dot(b), Node.new(i).label, t.red?(t.root.left)]
end
p pairs.map { |v, d, l, r| [v.x, d, l, r] }

# a call on nil inside one, rescued by its caller
begin
  t.rotate_left(Node.new(1))
rescue NoMethodError => e
  p [e.class, Node.new(2).label]
end

p Node.new(4).label

# Boxing the Rational for the polymorphic field can collect the fresh receiver.
class Box
  attr_accessor :x
  def initialize
    @x = "a"
  end
end
Box.new.x = 1r
