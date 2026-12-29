# A block call on a value known only at run time takes one arm for the classes that run the same #each: each value
# still runs its own class's #each and Enumerable method, and break, next, return and writes work as in a plain call.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
class Bag2 < Bag; end
class Bag3 < Bag; end
class Bag4 < Bag3; end
class Rev < Bag
  def each
    @a.reverse_each { |x| yield x }
    self
  end
end
class RevSub < Rev; end
class OwnMap < Bag
  def map
    ["own", yield(0)]
  end
end
class Twice < Bag
  def each = yield(0)
end
class Twice
  def each
    yield 40
    yield 41
    self
  end
end
module Doubled
  def each = super { |x| yield x * 2 }
end
class Front < Bag
  prepend Doubled
end
class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
  end
end
class PairsSub < Pairs; end

class Holder
  def initialize(v) = @v = v
  def to_h = @v
end
VALUES = [Bag.new(1, 2, 3), Bag2.new(4, 5, 6), Bag3.new(7, 8, 9), Bag4.new(1, 3, 5), Rev.new(1, 2, 3), RevSub.new(4, 5, 6),
          OwnMap.new(1, 2, 3), Twice.new(1, 2, 3), Front.new(1, 2, 3), Pairs.new, [3, 2, 1], { a: 1 }, (1..3)]
HOLDERS = VALUES.map { |v| Holder.new(v) }

def mapped(h)
  n = 0
  r = h.to_h.map { |x| n += 1; next :skip if x == 2; [x, n] }
  [r, n]
end
def broken(h)
  h.to_h.map { |x| break [:broke, x] if x == 5 || x == 2; x }
end
def returned(h)
  h.to_h.each_with_index { |x, i| return [:ret, x, i] if i == 1 }
  :none
end
def picked(h) = h.to_h.select { |x| x != 1 }
def rejected(h) = h.to_h.reject { |x, _y| x == 3 }
def flat(h) = h.to_h.flat_map { |x| [x, x] }
def nested(h, g)
  h.to_h.map { |x| g.to_h.map { |y| [x, y] }.size }
end
def folded(h)
  seen = []
  h.to_h.each_slice(2) { |s| seen << s }
  seen
end

HOLDERS.each do |h|
  puts h.to_h.class
  p mapped(h), broken(h), returned(h), picked(h).to_a, rejected(h).to_a, flat(h), folded(h)
  p nested(h, HOLDERS[1])
end

p mapped(Holder.new(PairsSub.new)), broken(Holder.new(PairsSub.new))
