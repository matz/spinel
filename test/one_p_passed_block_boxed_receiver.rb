# `one?` given a block that is passed on (`&block`), on a receiver whose class
# only the run time knows. any?, all? and none? walk the value there with the
# block; one? had no such walk, so where the call reached it (a delegator whose
# program also calls count with a block) an Array was read as a Hash and raised
# NoMethodError.
require "delegate"

class List < SimpleDelegator; end

class Holder
  attr_reader :value
  def initialize(v) = @value = List.new(v)
end

t = Holder.new([1, 2]).value
p t.count { |x| x == 2 }
p t.one? { |x| x == 2 }
p t.one? { |x| x > 0 }
p t.one? { |x| x > 5 }
p t.any? { |x| x == 2 }
p t.none? { |x| x == 2 }

h = Holder.new({ a: 1, b: 2 }).value
p h.one? { |k, v| v == 2 }
p h.one? { |k, v| v > 0 }

def fwd(t, &b) = t.one?(&b)

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = (@a.each(&b); self)
end


Row = Struct.new(:a, :b, :c)

[[1, 2, 3], [], [2, 2], 1..4, { a: 1, b: 2 }, [1, 2, 3].each, Bag.new(1, 2, 3), Row.new(1, 2, 3)].each do |v|
  p fwd(v) { |x, y| (y || x) == 2 }
end
p fwd([nil, 1, false])
p fwd([nil, 1, 2])

[nil, 3].each do |v|
  fwd(v) { |x| x }
rescue NoMethodError => e
  puts e.message
end

# the walk stops at the second match: no more items are pulled
gen = Enumerator.new { |y| i = 0; loop { puts "pull #{i}"; y << i; i += 1 } }
p fwd(gen) { |x| x.odd? }
seen = []
p fwd([1, 3, 5, 7]) { |x| seen << x; x.odd? }
p seen
