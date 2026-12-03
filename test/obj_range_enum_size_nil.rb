# The size of a Range of the program's objects, and of the Enumerators over
# one, is nil (a beginless one cannot be iterated), typed or held in a value
# that may be nil; count and the members still walk.

class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ = V.new(@n + 1)
  def <=>(o) = @n <=> o.n
  def inspect = "V#{@n}"
end

v = (V.new(1)..V.new(3))
p v.each.size
p v.reverse_each.size
p v.each_with_index.size
p v.map.size
p v.select.size
p v.each_slice(2).size
p v.each_cons(2).size
p v.each_entry.size
p v.each.with_index.size
p v.each_with_object([]).size
p v.size
p v.count
p v.each.to_a
p v.reverse_each.first(2)

vv = v
vv = nil if ARGV.size > 99
p vv.each.size
p vv.reverse_each.size
p vv.each_with_index.size
p vv.map.size
p vv.select.size
p vv.each_slice(2).size
p vv.each_cons(2).size
p vv.each_entry.size
p vv.each.with_index.size
p vv.each_with_object([]).size
p vv.size
p vv.count
p vv.each.to_a
p vv.reverse_each.first(2)
p vv.each_with_index.to_a
p vv.each_slice(2).to_a

# an exclusive one, a beginless one and an endless one
x = (V.new(1)...V.new(4))
p x.size, x.count, x.each.size, x.each_slice(2).to_a
b = (..V.new(2))
begin; b.size; rescue TypeError => e; p e.message; end
bb = b
bb = nil if ARGV.size > 99
begin; bb.size; rescue TypeError => e; p e.message; end
e = (V.new(1)..)
p e.size
ee = e
ee = nil if ARGV.size > 99
p ee.size
