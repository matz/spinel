# method(:name).call of a method of the program's Enumerable reopening on an Array, a Hash and a Range
module Enumerable
  def twice = map { _1 * 2 }
  def each_pair_sum = each_slice(2).map(&:sum)
  def tagged(t = :x) = map { |e| [t, e] }
end
class Bag
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b) = @xs.each(&b)
  def twice = super
end
p Bag.new(1, 2).twice
p [1, 2].method(:twice).call
p({ a: 1 }.method(:twice).call)
p (1..3).method(:twice).call
p [1, 2, 3, 4].method(:each_pair_sum).call
p [1, 2].method(:tagged).call
p [1, 2].method(:tagged).call(:y)
p [3, 4].method(:twice).to_proc.call
p [5].method(:twice).owner
m = [6].method(:twice)
p m.arity, m.name
