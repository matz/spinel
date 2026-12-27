# A blockless count, minmax, find_index, inject or predicate runs the method
# of a reopened Enumerable, on a receiver whose class has none of its own.
$q = 1

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = (@a.each(&b); self)
end
class SubBag < Bag; end
class Own
  include Enumerable
  def each = yield(1)
  def count = :own
end
Pair = Struct.new(:a, :b)

# ahead of the reopening: the builtin's
p({a: 1}.count, (1..3).inject(:+), Bag.new(3, 1).minmax, [1, 2, 3].each_slice(2).first)
p [1, 2].each_entry.each { |x| p x }

def early(x) = [x.count, x.none?]

module Enumerable
  def count(*a) = [:count, self.class, a]
  def minmax = [:minmax, first]
  def find_index(v = :none) = [:find_index, v]
  def inject(*a) = [:inject, a, to_a.size]
  def none? = :none
  def first(*) = :first
end
Enumerable.class_eval do
  def tally = :tally
end
Enumerable.module_eval { def all?(pat = nil) = [:all, pat] }

p({a: 1}.count, Bag.new(1).count, SubBag.new(1).count, Own.new.count, [1, 2].each.count)
p [1, 2].count, (1..3).count          # their own
p({a: 1}.minmax, Bag.new(2).minmax, (1..3).minmax)
p({a: 1}.find_index([:a, 1]), (1..2).find_index(2), [5, 6].find_index(6))
p [1, 2].inject(:+), (1..3).inject(4, :+), {a: 1}.inject(:+), Pair.new(1, 2).inject(:+)
p({a: 1}.none?, (1..2).none?, [1].none?)
p({a: 1}.all?, (1..2).all?(Integer), [1].all?)
p [1].tally, {a: 1}.tally, Bag.new(1).tally

[{a: 1}, [1, 2], (1..3), Bag.new(4), Own.new, "abc", 5].each do |x|
  p x.count
rescue NoMethodError, ArgumentError => e
  p e.class
end
[{a: 1}, [1, 2], Bag.new(4), 5].each do |x|
  p x.inject(:+)
rescue NoMethodError => e
  p e.class
end

# a window's Enumerator
p [1, 2, 3].each_slice(2).count, [1, 2, 3].each_cons(2).first
