require "set"

module Enumerable
  def excluding(*elements)
    elements.flatten!(1)
    reject { |element| elements.include?(element) }
  end
  alias :without :excluding

  def doubled
    map { |x| x * 2 }
  end
  alias twice doubled
  alias :again :twice

  def tally_size
    to_a.size
  end
  alias_method :count_all, :tally_size

  def one = "old"
  alias :two :one
  def one = "new"

  def skipping(*xs) = reject { |x| xs.include?(x) }
  alias omitting skipping
  def omitting(*xs) = [:redefined]
end

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end

p [1, 2, 3, 4].excluding(2, 3)
p [1, 2, 3].without(1)
p({ a: 1, b: 2 }.excluding(:b))
p (1..4).excluding(2)
p (1..4).without(2, 4)
p [1, 2, 3].twice
p (1..3).twice
p [5, 6].doubled
p [1, 2, 3].count_all
p (1..5).count_all
p({ a: 1 }.count_all)
p [1, 2].again
p (1..2).again
p [1].one, [1].two
p (1..2).one, (1..2).two
p Bag.new(1, 2, 3).without(2)
p Bag.new(1, 2, 3).excluding(2)
p Bag.new(1, 2, 3).twice
p Bag.new(1, 2).again
p Bag.new(4, 5).count_all
p Set.new([1, 2, 3]).without(2)
p Set.new([1, 2]).twice
p [1, 2, 3].omitting(1)
p({ a: 1 }.omitting([:a, 1]))
p [1, 2, 3].skipping(1)
