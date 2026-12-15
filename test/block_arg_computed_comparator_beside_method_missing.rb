# sort and max with a computed `&` comparator on an Array, in a program with
# a method_missing in another class: the Proc is the comparator.
class D
  def initialize(o) = @o = o
  def method_missing(m, *a) = @o.__send__(m, *a)
end
cbs = [proc { |x, y| y <=> x }, nil]
p [3, 1, 2].sort(&cbs[0]), [3, 1, 2].max(&cbs[0]), [3, 1, 2].sort(&cbs[1])
p D.new([1]).size
