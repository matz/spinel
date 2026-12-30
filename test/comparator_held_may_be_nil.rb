# sort, min, max and minmax with a comparator read from an instance variable
# or a global that holds nil: it is a call without a block.
class Order
  def initialize(&by) = @by = by
  def all(v) = [v.sort(&@by), v.min(&@by), v.max(&@by), v.minmax(&@by)]
  def sort_in_place(v)
    v.sort!(&@by)
    v
  end
end
down = Order.new { |a, b| b <=> a }
none = Order.new
p down.all([3, 1, 2]), none.all([3, 1, 2])
p down.sort_in_place([3, 1, 2]), none.sort_in_place([3, 1, 2])

class RangeOrder
  def initialize(&by) = @by = by
  def all(r) = [r.sort(&@by), r.min(&@by), r.max(&@by), r.minmax(&@by)]
end
p RangeOrder.new { |a, b| b <=> a }.all(1..3), RangeOrder.new.all(1..3)

class PairOrder
  def initialize(&by) = @by = by
  def all(h) = [h.sort(&@by), h.min(&@by), h.max(&@by)]
end
p PairOrder.new { |a, b| b <=> a }.all({ b: 1, a: 2 }), PairOrder.new.all({ b: 1, a: 2 })

$by = nil
p [3, 1].sort(&$by), [3, 1].min(&$by)
$by = proc { |a, b| b <=> a }
p [1, 3].sort(&$by), [3, 1].min(&$by)
