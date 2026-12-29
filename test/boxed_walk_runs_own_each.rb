# A walk of a value whose class is known only as it runs calls the value's own
# each, the one that stands at the call, and never its to_a.
class Bag
  include Enumerable
  def each
    yield 1
    self
  end
end
def walk(x)
  out = []
  x.each { |v| out << v }
  out
end
def idx(x)
  out = []
  x.each_with_index { |v, i| out << [v, i] }
  out
end
def mp(x) = x.map { |v| [v] }
xs = [[3, 4], Bag.new, { k: 1 }]
xs.each { |x| p walk(x), idx(x), mp(x) }
class Bag
  def each
    yield 9
    yield 8
    self
  end
end
xs.each { |x| p walk(x), idx(x), mp(x) }
class Bag
  def to_a = [:never]
end
xs.each { |x| p walk(x), idx(x), mp(x) }

class Rr < Range; end
class Own < Range
  def each
    yield 100
  end
end
def walk(x)
  out = []
  x.each { |v| out << v }
  out
end
def brk(x)
  x.each { |v| return v if v > 1 }
  :none
end
def stop(x)
  n = 0
  x.each { |v| break if v > 2; n += v }
  n
end
vals = [(1..3), [5, 6], Rr.new(1, 4), Own.new(1, 2), { 3 => 4 }.keys]
vals.each { |v| p walk(v), brk(v), stop(v) }
class Range
  def each
    yield 7
    yield 1
    self
  end
end
vals.each { |v| p walk(v), brk(v), stop(v) }
