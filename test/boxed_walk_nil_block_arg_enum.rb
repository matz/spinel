# A walk over a boxed receiver handed a block argument that is nil answers
# the Enumerator the call makes without a block.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
def fa(t, &b) = Box.new(t).v.find_all(&b)
p fa([3, 1, 2])
p fa([3, 1, 2]) { |x| x > 1 }
def mp(t, &b) = Box.new(t).v.map(&b)
p mp([1, 2])
p mp([1, 2]) { |x| x * 2 }
p mp([1, 2]).with_index.to_a
