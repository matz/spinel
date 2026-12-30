# Two Arrays behind a forwarder, beside a class that has the methods with a *rest but no object: the receiver is always
# an Array, whose method with no block answers its Enumerator.
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
end

class Bag
  def group_by(*r) = [:bag, r]
  def partition(*r) = [:bag, r]
  def sort_by(*r) = [:bag, r]
  def each_entry(*r) = [:bag, r]
  def index(*r) = [:bag, r]
  def find_index(*r) = [:bag, r]
  def reject(*r) = [:bag, r]
  def flat_map(*r) = [:bag, r]
end

ints = Fwd.new([3, 4, 3])
pairs = Fwd.new([[3, 4]])

p ints.group_by.class, pairs.group_by.first(1), ints.group_by { |x| x > 3 }
p ints.partition.class, pairs.partition.first(1), ints.partition { |x| x > 3 }
p ints.sort_by.class, pairs.sort_by.first(1), ints.sort_by { |x| -x }
p ints.each_entry.class, pairs.each_entry.first(1)
ints.each_entry { |x| p x }
p ints.index.class, pairs.index.first(1), ints.index(4)
p ints.find_index.class, pairs.find_index.first(1), ints.find_index(4)
p ints.reject.class, pairs.reject.first(1), ints.reject { |x| x > 3 }
p ints.flat_map.class, pairs.flat_map.first(1), ints.flat_map { |x| [x, x] }
p ints.group_by.with_index { |_, i| i.even? }
