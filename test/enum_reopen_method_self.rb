# self in a reopened Enumerable's method of a builtin's name is the receiver,
# also for a call without one; each_entry passes a step's values as one Array.
Pair = Struct.new(:a, :b)

module Enumerable
  def any? = is_a?(Struct)
  def all? = respond_to?(:begin)
  def none? = hash == self.hash
  def cycle = self.class
  def minmax = (z = []; each_entry { |q| z << q }; z)
  def tally = (z = []; each_entry { |*q| z << q }; z)
  def one? = (z = []; each { |q| z << q }; z)
end

p Pair.new(1, 2).any?, (1..3).any?, (1..3).all?, ("a".."c").all?, [1].each.all?
p Pair.new(1, 2).none?, (1..3).none?, ("a".."c").none?, [1].each.none?
p Pair.new(1, 2).cycle, (1..3).cycle, ("a".."c").cycle, [1].each.cycle
[Pair.new(1, 2), 1..3, "a".."c", [1].each].each { |x| p [x.any?, x.all?, x.none?, x.cycle] }

p [4, 5].each_with_index.minmax, [4, 5].each_with_index.tally, [4, 5].each_with_index.one?
p({a: 1}.each_with_index.minmax, [4, 5].each.with_index(1).minmax, [4].map.with_index.minmax)
[[4, 5].each_with_index, {a: 1}.each_with_index].each { |x| p x.one? }
