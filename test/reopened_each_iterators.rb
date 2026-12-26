# The builtin iterators of a class with an each of its own (Enumerable's
# methods, to_enum) run the each that stands when they are called: a class
# body that defines it again changes what the next call walks, in a method
# called on both sides of it, on an object made before it, and in a subclass.
class W
  include Enumerable
  def each; yield 1; yield 2; end
end
class X < W; end

def walk(w)
  [w.map { |x| x }, w.to_a, w.first, w.include?(1), w.each_with_index.to_a, w.lazy.map { |x| x }.to_a, w.zip(w)]
end

def ask(w)
  [w.any? { |x| x > 5 }, w.all? { |x| x > 5 }, w.none?(7), w.find { |x| x > 1 }, w.count, w.max, w.tally, w.partition { |x| x > 1 }]
end

w = W.new
x = X.new
p walk(w), walk(x), ask(w)
p w.sort_by { |v| -v }, w.reduce(:+), w.each_slice(1).to_a, w.select(&:even?), w.to_enum.next
p w.any? { |v| v > 5 }

class W
  def each; yield 7; yield 8; end
end
p walk(w), walk(x), ask(w)
p w.sort_by { |v| -v }, w.reduce(:+), w.each_slice(1).to_a, w.select(&:even?), w.to_enum.next
p w.any? { |v| v > 5 }

# one that answers an enumerator without a block
class W
  def each
    return to_enum(:each) unless block_given?
    yield 9
  end
end
p walk(w), w.each.next, w.sum, w.group_by { |v| v }

# one that hands its block on
class B
  include Enumerable
  def each(&b) = [1, 2].each(&b)
end
b = B.new
p b.any? { |v| v > 5 }, b.to_a
class B
  def each(&b) = [7, 8].each(&b)
end
p b.any? { |v| v > 5 }, b.to_a

# made twice before any object of the class exists: the last one alone runs
class T
  include Enumerable
  def each; yield 1; end
end
class T
  def each; yield 2; end
end
t = T.new
p t.to_a, t.map { |v| v * 2 }

# a method each calls is made again
class S
  include Enumerable
  def step = 1
  def each; yield step; yield step + 1; end
end
s = S.new
p s.map { |v| v }, s.any? { |v| v > 5 }
class S
  def step = 10
end
p s.map { |v| v }, s.any? { |v| v > 5 }

# a subclass overriding each via alias_method keeps its own each
class BaseAlias
  include Enumerable
  def each; yield :b1; end
end
class SubAlias < BaseAlias
  def my_each; yield :sub; end
  alias_method :each, :my_each
end
p SubAlias.new.to_a, SubAlias.new.map { |v| v }
class BaseAlias
  def each; yield :b2; end
end
p SubAlias.new.to_a, BaseAlias.new.to_a

# yield-shape discovery stays packed across earlier each versions when pinning is declined
class BaseYield
  include Enumerable
  def each; yield 1, 2; end
end
class SubYield < BaseYield
  def each; yield 9; end
end
p BaseYield.new.to_a, SubYield.new.to_a
if !ARGV.empty?
  class BaseYield
    def each; yield 3; end
  end
end
p BaseYield.new.to_a
