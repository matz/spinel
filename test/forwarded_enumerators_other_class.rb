# A forwarder reaches an Array's own method while another class has one of the same name that takes a *rest: with no
# block the Array answers its Enumerator, the other class whatever its method gives.
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, x = false) = true
end

class Bag
  def group_by(*r) = [:bag, r]
  def partition(*r) = [:bag, r]
  def min_by(*r) = [:bag, r]
  def each_entry(*r) = [:bag, r]
  def index(*r) = [:bag, r]
  def rindex(*r) = [:bag, r]
  def select(*r) = [:bag, r]
  def each_with_index(*r) = [:bag, r]
end

def show(r) = p(r.is_a?(Enumerator) ? [:enum, r.first(2), r.inspect] : r)

ints = Fwd.new([3, 4, 3])
pairs = Fwd.new([[3, 4]])
bag = Fwd.new(Bag.new)

show ints.group_by
show pairs.group_by
show bag.group_by
show ints.group_by { |x| x.odd? }
show ints.partition
show pairs.partition
show bag.partition
show ints.min_by
show bag.min_by
show ints.each_entry
show pairs.each_entry
show bag.each_entry
show ints.index
show ints.index(4)
show pairs.index([3, 4])
show bag.index(4)
show ints.rindex
show ints.rindex(3)
show bag.rindex
show ints.select
show pairs.select
show bag.select(1, 2)
show ints.each_with_index
show pairs.each_with_index
show bag.each_with_index
p ints.group_by.with_index { |x, i| i.zero? ? :first : x }
