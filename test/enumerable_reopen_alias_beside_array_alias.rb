# Array and Enumerable each define a method and an alias of it under the
# same two names: an includer of Enumerable and a Range run Enumerable's
# through the alias, an Array runs its own.
class Array
  def excluding(*elements)
    [:array, self - elements.flatten(1)]
  end
  alias :without :excluding

  def twice = :arr
  alias_method :dbl, :twice
end

module Enumerable
  def excluding(*elements)
    elements.flatten!(1)
    [:enumerable, reject { |element| elements.include?(element) }]
  end
  alias :without :excluding

  def twice = map { |x| x * 2 }
  alias dbl twice
end

class Bag
  include Enumerable
  def initialize(v) = @v = v
  def each(&b) = @v.each(&b)
end

p Bag.new([1, 2, 3, 4, 5]).without(3, 5)
p Bag.new([1, 2, 3, 4, 5]).without([1, 2])
p Bag.new([1, 2, 3]).excluding(1)
p [1, 2, 3, 4, 5].without(3, 5)
p [1, 2, 3].excluding([1])
p (1..5).without(3)
p (1..5).excluding(1, 2)
p Bag.new([1, 2]).dbl
p [1].dbl
p [1].twice
p (1..2).dbl
p (1..2).twice
