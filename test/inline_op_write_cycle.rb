# A method reached again from its own `x += y`, through the user's operator,
# builds with gcc: it is a recursion, which cannot be forced inline.
class Bag
  attr_reader :n

  def initialize(n)
    @n = n
  end

  def note(v)
    @n += v
    self
  end

  def +(v) = note(v)
end

b = Bag.new(1)
b + 2
p b.n
c = Bag.new(Bag.new(3))
c + 4
p c.n.n

class Chain
  attr_reader :o

  def initialize(o)
    @o = o
  end

  def add(v) = bump(v)
  alias + add

  def bump(v)
    x = @o
    if x
      x += v
      @o = x
    end
    self
  end

  def depth = @o ? 1 + @o.depth : 0
end

a = Chain.new(Chain.new(nil))
p (a + 1).depth

class Node
  attr_reader :o

  def initialize(o)
    @o = o
  end

  def +(v) = bump(v)

  def bump(v)
    y = (@o += v) if @o
    p y.class if y
    self
  end

  def depth = @o ? 1 + @o.depth : 0
end

p((Node.new(Node.new(nil)) + 1).depth)
