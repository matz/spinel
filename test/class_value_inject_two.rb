# `inject` with two arguments or a splat, and a block, on a value that may be
# a class with its own `inject`: the class's method gets the block, the builtin
# ignores it once it has a seed and an operator.
class Own
  def self.inject(*a) = [a, yield(1, 2)]
  def self.reduce(a, b = nil) = [a, b, yield(3, 4)]
end

def splatted(t, a) = t.inject(*a) { |m, y| m + y }
def written(t) = t.reduce(10, :+) { |m, y| m * y }
def led(t, a) = t.inject(5, *a) { |m, y| m + y }

p splatted([3, 4], [])
p splatted([3, 4], [10])
p splatted([3, 4], [10, :*])
p splatted(Own, [])
p splatted(Own, [5])
p splatted(Own, [5, 6])
p splatted(Own, [5, 6, 7])
p written([1, 2, 3])
p written(Own)
p led([1, 2], [])
p led([1, 2], [:*])
p led(Own, [8, 9])
