# A delegator forwards to a class that extends Enumerable with a splat and a block that may be absent: the class's
# own methods of the names, which take a rest, leave the walked values' calls their counts
require "delegate"

class List < SimpleDelegator; end

class Own
  extend Enumerable
  def self.each
    yield 7
    yield 3
  end
end

o = List.new(Own)
p o.sum, o.sum(1), o.sum(0.5), o.sum { |x| x * 2 }, o.sum(1) { |x| x * 2 }
p o.any?, o.all?(Integer), o.none?(9), o.one?(7), o.include?(3)
p o.find { |x| x == 3 }, o.find { |x| x > 9 }
p o.min, o.max(2), o.first, o.first(1), o.inject(:+), o.count(7)

# ...as does one written by hand
class Walk
  include Enumerable
  def each = yield(5)
end
class Hand
  def self.sum(*a, &b) = Walk.new.sum(*a, &b)
end
h = List.new(Hand)
p h.sum, h.sum(2), h.sum { |x| x * 3 }
