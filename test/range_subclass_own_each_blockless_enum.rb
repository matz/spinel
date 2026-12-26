# The Enumerators a blockless call makes on a Range subclass with an #each
# of its own walk that #each, typed or boxed, and a map or select one
# shows the receiver, as it does for any class whose #each it walks.
class R3 < Range
  def each
    yield :r3
    yield :r4
  end
end
r = R3.new(1, 2)
p r.map.to_a, r.each_slice(2).to_a, r.each_with_index.to_a, r.map, r.select
b = [R3.new(1, 2), "x"][0]
p b.map.to_a, b.each_slice(2).to_a, b.each_with_index.to_a, b.each_cons(2).to_a, b.each_entry.to_a
p b.each_with_index.map { |x, i| [x, i] }
p b.map, b.select
c = [(1..3), "x"][0]
p c.map.to_a, c.each_slice(2).to_a, c.map

class K
  include Enumerable
  def each = yield(1)
end
k = K.new
p k.map.inspect.start_with?("#<Enumerator: #<K:"), k.select.to_a
