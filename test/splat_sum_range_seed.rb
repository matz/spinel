# x.sum(*list) on a value of any class that can be a Range: the seed is an
# element of the list, so the Range's answer is a value of any class too.
class Bag
  def sum(x = 0) = x == 0 ? "none" : x
end

class Deleg
  def initialize(t) = @t = t
  def sum(*a, &b) = @t.sum(*a, &b)
end

def ints(n) = Array.new(n) { |i| i + 1 }
def floats(n) = Array.new(n) { |i| i + 0.5 }

[Deleg.new(Bag.new), Bag.new, [1, 2], 1..3, [4, 5].each].each do |x|
  p x.sum(*ints(0)), x.sum(*ints(1)), x.sum(*floats(1))
end
