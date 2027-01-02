# The use the class's documentation shows: a method of a Lazy that makes another by Lazy.new, also of an endless one.
module Enumerable
  def filter_twice(&blk) = map(&blk).compact
end
class Enumerator::Lazy
  def filter_twice
    Lazy.new(self) do |yielder, *vals|
      result = yield(*vals)
      yielder << result if result
    end
  end
end
p (1..Float::INFINITY).lazy.filter_twice { |i| i * 2 if i.even? }.first(5)
class Enumerator::Lazy
  def every(n)
    i = -1
    Lazy.new(self) { |y, *v| y.yield(*v) if ((i += 1) % n).zero? }
  end
end
class Enumerator
  class Lazy
    def pairs = Lazy.new(self, size) { |y, v| y << [v, v] }
  end
end
p (1..).lazy.every(3).map { |x| x * 2 }.first(3)
p (1..4).lazy.pairs.to_a, (1..4).lazy.pairs.size, (1..4).lazy.select(&:even?).pairs.to_h
l = (1..3).lazy.pairs
p l.name rescue puts "no name"
p Enumerator::Lazy, Enumerator::Lazy.name, l.class
l.with_index { |x, i| p [x, i] }
def every(src, n)
  i = -1
  Enumerator::Lazy.new(src, src.size && src.size / n) do |y, v|
    y << v if ((i += 1) % n).zero?
  end
end
e = every(("a".."z").to_a, 5)
p e.size, e.to_a, e.with_index.map { |c, i| c * (i + 1) }.first(3)
def dedupe(l) = Enumerator::Lazy.new(l) { |y, v| (@last == v) || (y << (@last = v)) }
p dedupe([1, 1, 2, 2, 1].lazy).to_a
x = Enumerator::Lazy.new([1, 2, 3]) { |y, v| y << v }
p x.next, x.next, x.next
begin
  x.next
rescue StopIteration
  puts "end"
end
