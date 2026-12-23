# A class's own `lazy` answers what its body answers, not an
# Enumerator::Lazy: its class, the chain after it and its value; beside it,
# a builtin's lazy in the same program stays Enumerable's
class Box
  def lazy = @memo ||= {}
end
p Box.new.lazy.class
b = Box.new
b.lazy[:k] = 1
p b.lazy
p b.lazy.map { |k, v| [k, v + 1] }
p b.lazy.select { |k, v| v > 0 }.class

class Feed
  def initialize(xs) = @xs = xs
  def lazy = @xs.map { |x| x * 10 }
end
p Feed.new([1, 2]).lazy.class
p Feed.new([1, 2]).lazy.map { |x| x + 1 }
p Feed.new([1, 2]).lazy.first

class Nums
  include Enumerable
  def each
    yield 1
    yield 2
    yield 3
  end
end
p Nums.new.lazy.class
p Nums.new.lazy.map { |x| x * 2 }.first(2)
p [1, 2, 3].lazy.class
p [1, 2, 3].lazy.select(&:odd?).to_a
p (1..Float::INFINITY).lazy.map { |x| x * x }.first(3)
x = ARGV.size > 99 ? [1, 2] : Box.new
p x.lazy.class
def mk(o) = o.lazy
p mk(Box.new).class
