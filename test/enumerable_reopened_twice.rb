# An own class's call gets the version of Enumerable's method that the
# reopenings run so far have left.
class Bag
  include Enumerable
  def each
    yield 3
    yield 1
  end
end

def total(b) = b.sum

p Bag.new.sum, total(Bag.new)
module Enumerable
  def sum = :one
end
p Bag.new.sum, total(Bag.new)
module Enumerable
  def sum = :two
end
p Bag.new.sum, total(Bag.new)
