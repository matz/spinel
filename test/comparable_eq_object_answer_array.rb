# spinel: share
# A <=> that answers an Array, whose only > is the one this program gives it:
# not equal, as that > says, and no error.
class Array
  def >(o) = true
end

class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

# an Integer below 6, an Array from there
class ByArray < Value
  include Comparable
  def <=>(o) = @n > 5 ? [@n - o.n] : @n - o.n
end

p ByArray.new(7) == ByArray.new(7), ByArray.new(7) != ByArray.new(7), ByArray.new(1) == ByArray.new(1)
p all(ByArray.new(7), ByArray.new(7)), all(ByArray.new(1), ByArray.new(1)), all(ByArray.new(1), ByArray.new(2))

boxed = [ByArray.new(7), ByArray.new(1), 5]
p boxed[0] == ByArray.new(7), boxed[1] == ByArray.new(1), boxed.include?(ByArray.new(1))
