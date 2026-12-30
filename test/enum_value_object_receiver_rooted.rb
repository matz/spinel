# An Enumerator of a value-type object keeps itself while the object it shows is boxed.
class L
  include Enumerable
  def initialize(n) = @n = n
  def each
    @n.times { |i| yield i }
  end
  def inspect = "L(#{@n})"
  def up = L.new(@n + 1)
end
l = L.new(2)
20.times { l.up.map }
p l.up.map, l.up.find, l.up.each_slice(2), l.up.map.with_index(1).to_a
