# min(n) and max(n) handed the method's own anonymous `&`, with a block given
# and without one.
def low(a, n, &) = a.min(n, &)
def high(a, n, &) = a.max(n, &)
def both(a, n, &)
  lo = a.min(n, &)
  hi = a.max(n, &)
  [lo, hi, a.min(&), a.sort(&)]
end

[[3, 1, 2], %w[b a c], 1..4, { b: 1, a: 2 }].each do |a|
  p low(a, 2) { |x, y| y <=> x }, high(a, 2) { |x, y| y <=> x }
  p low(a, 2), high(a, 2)
end
p both([3, 1, 2], 2) { |x, y| y <=> x }
p both([3, 1, 2], 2)

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&) = @a.each(&)
  def low(n, &) = min(n, &)
  def high(n, &) = self.max(n, &)
end
p Bag.new(3, 1, 2).low(2) { |x, y| y <=> x }, Bag.new(3, 1, 2).high(2) { |x, y| y <=> x }
p Bag.new(3, 1, 2).low(2), Bag.new(3, 1, 2).high(2)

def rest(*, &) = [3, 1, 2].min(*, &)
p rest(2) { |x, y| y <=> x }, rest(&:<=>), rest(1)
def in_block(n, &) = [[3, 1], [2, 5]].map { |a| a.max(n) }.min(n, &)
p in_block(1) { |x, y| y <=> x }, in_block(1)
