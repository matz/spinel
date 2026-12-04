# A yield in a block given to an #each that takes its block as a parameter
# and hands it on (to the children's #each, to an Array's #each, or to
# another object of its own class) reaches the block of the method it is
# written in, as in CRuby.
class Node
  attr_reader :v
  def initialize(v, *kids) = (@v = v; @kids = kids)
  def each(&block)
    block.call(self)
    @kids.each { |k| k.each(&block) }
  end
  def vals
    acc = []
    each { |x| acc << yield(x.v) }
    acc
  end
  def count_if
    n = 0
    each { |x| n += 1 if yield(x) }
    n
  end
  def nested
    acc = []
    each { |x| [1].each { |o| acc << yield(x.v + o) } }
    acc
  end
end
def picked(o)
  acc = []
  o.each { |x| acc << x.v if yield(x) }
  acc
end
class Fw
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def twice
    r = []
    each { |x| r << yield(x) * 2 }
    r
  end
end
class Countdown
  def initialize(n) = @n = n
  def each(&b)
    b.call(@n)
    Countdown.new(@n - 1).each(&b) if @n > 1
  end
  def total
    t = 0
    each { |x| t += yield(x) }
    t
  end
end
tree = Node.new(1, Node.new(2), Node.new(3, Node.new(4)))
p tree.vals { |v| v * 10 }
p tree.count_if { |n| n.v > 1 }
p tree.nested { |v| v }
p picked(tree) { |n| n.v.even? }
p Fw.new(1, 2).twice { |x| x + 1 }
p Countdown.new(3).total { |x| x * x }
p tree.vals { |v| break :early if v == 3; v }
def first_big(t)
  t.vals { |v| return v if v > 2; v }
  :none
end
p first_big(tree)
