# `super(*a, &b)` from each_with_index or reverse_each of an Array subclass: the walk answers the receiver, an argument
# raises ArgumentError, and a literal block in place of `&b` is the walk's
class L < Array
  def each_with_index(*a, &b) = super(*a, &b)
  def reverse_each(*a, &b) = super(*a) { |x| b.call(x) }
  def map(*a, &b) = super(*a, &b)
end
l = L.new([5, 6])
p l.each_with_index { |x, i| p [x, i] }
p l.reverse_each { |x| p x }
p l.map { |x| x + 1 }
begin
  l.each_with_index(1) { |x, i| p x }
rescue ArgumentError => e
  p e.message
end
class M < Array
  def each_with_index(*a, &b)
    r = super(*a) { |x, i| b.call(i, x) }
    p r.class
    r
  end
end
p M.new([7]).each_with_index { |i, x| p [i, x] }
