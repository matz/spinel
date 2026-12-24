# A Data has no size of its own: with Enumerable its blockless calls give an
# Enumerator whose size is nil, or the size the class defines.
A = Data.define(:l) do
  include Enumerable
  def each = l.each { |x| yield x }
end
B = Data.define(:l) do
  include Enumerable
  def each = l.each { |x| yield x }
  def size = l.size
end
a = A.new([1, 2, 3])
p [a.map.size, a.select.size, a.reject.size, a.group_by.size, a.map.to_a]
b = B.new([1, 2, 3])
p [b.map.size, b.select.size, b.reject.size, b.group_by.size]
