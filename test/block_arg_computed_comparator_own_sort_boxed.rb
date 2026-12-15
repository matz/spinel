# A boxed receiver that is an Array or an object of a class with a sort of
# its own, with a comparator read from an Array: the Array sorts with the
# Proc or without a block, and the object's method takes the block.
class Bag
  def initialize(*v) = @v = v
  def sort(&b) = [:own_sort, b ? @v.sort(&b) : @v.sort]
end
cbs = [proc { |a, b| b <=> a }, nil]
xs = [[3, 1, 2], Bag.new(5, 4, 6)]
p xs[0].sort(&cbs[0]), xs[1].sort(&cbs[0])
p xs[0].sort(&cbs[1]), xs[1].sort(&cbs[1])
