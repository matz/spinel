# An Integer or a Float that may be nil keeps its nil through the yield of a
# method the compiler made a function taking its block as a Proc: a class's
# each under Enumerable's to_a and the others, a method that walks itself,
# a yield inside a Thread
class Cursor
  include Enumerable
  def initialize(a) = @a = a
  def each
    i = 0
    while i <= @a.size
      yield @a[i]
      i += 1
    end
  end
end

c = Cursor.new([4, 5])
p c.to_a, c.entries, c.count, c.include?(nil), c.to_a.last.nil?
p c.reject(&:nil?), c.sort_by(&:to_i), c.first(3), c.uniq, c.tally
p c.any?, c.all?, c.none?, c.one?, c.any?(nil), c.none?(Integer), c.zip([1, 2, 3])
p c.each_entry.to_a, c.reverse_each.to_a, c.each_slice(2).to_a, c.drop(1), [*c]
c.each_with_index { |v, i| p [v, i] }

class One
  include Enumerable
  def initialize(v) = @v = v
  def each
    yield @v
    self
  end
end

[One.new(nil), One.new(1)].each { |o| p o.to_a, o.count(nil) }
x = One.new(nil)
y = One.new(3)
p x.to_a, y.to_a, x.grep(nil), y.grep(Integer), y.sum, y.map { |v| v + 1 }, x.group_by(&:nil?)

class Reading
  include Enumerable
  attr_reader :low, :high
  def initialize(low, high) = (@low = low; @high = high)
  def each
    yield low
    yield high
  end
end
f = Reading.new(nil, 7.5)
g = Reading.new(3.25, 7.5)
p f.to_a, g.to_a, f.count(nil), g.sum, f.tally, f.any?, f.all?, g.max, f.entries.compact

Pair = Struct.new(:a, :b) do
  include Enumerable
  def each
    yield a
    yield b
  end
end
p Pair.new(1, nil).to_a, Pair.new(nil, 2).entries, Pair.new(1, 2).sort

class Tree
  def initialize(v, kids) = (@v = v; @kids = kids)
  def walk
    yield @v
    @kids.each { |k| k.walk { |q| yield q } }
  end
  def values
    o = []
    walk { |q| o << q }
    o
  end
end
t = Tree.new(nil, [Tree.new(1, []), Tree.new(nil, [])])
p t.values
t.walk { |q| p q.nil? }

class Later
  def initialize(v) = @v = v
  def run
    Thread.new { yield @v }.join
  end
end
Later.new(nil).run { |q| p q }
Later.new(4).run { |q| p q }
