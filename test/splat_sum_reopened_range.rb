# x.sum(*list) on a value of any class, where the program's own Range#sum only
# raises: that arm has no value beside the others, and a seed from the list is
# a value of any class.
class Range
  def sum(x = 0) = raise(NotImplementedError, "no Range#sum")
end

class Bag
  def sum(x = 0) = x > 3 ? "many" : x
end

class Deleg
  def initialize(t) = @t = t
  def sum(*a, &b) = @t.sum(*a, &b)
end

def list(n) = Array.new(n) { |i| i + 1 }
def forward(x, *a, &b) = x.sum(*a, &b)

[Deleg.new(Bag.new), Bag.new, [1, 2], 1..3, [4, 5].each].each do |x|
  2.times do |n|
    p x.sum(*list(n))
    p forward(x, *list(n))
  rescue NotImplementedError => e
    p e.message
  end
end
p [1.5, 2].sum(*list(1)), [].sum(*list(1))
