# An ivar another write makes a general Array still holds the Array its method was given, not a copy
class Keep
  attr_reader :a
  def initialize(a) = @a = a
  def reset = @a = [1, "s"]
end
arr = [1, 2]
k = Keep.new(arr)
p k.a.equal?(arr)
arr << 3
p k.a
k.a << 4
p arr
k.reset
p k.a, arr

# set from outside, by name
class Named
  attr_reader :b
  def initialize(b) = @b = b
end
nums = [1.5, 2.5]
n = Named.new(nums)
nums << 3.5
p n.b, n.b.equal?(nums)
Named.new([0.5]).instance_variable_set(:@b, [:x, nil])

# two parameters of different kinds
class Either
  attr_reader :c
  def ints(c) = @c = c
  def strs(c) = @c = c
end
i = [1]; s = ["a"]
e = Either.new
e.ints(i); i << 2; p e.c
e.strs(s); s << "b"; p e.c, e.c.equal?(s)

# a subclass's write, an argument through another method, and the array of a caller's caller
class Base
  attr_reader :d
  def set(d) = @d = d
end
class Sub < Base
  def mix = @d = ["m", 1]
end
def hand(o, x) = o.set(x)
def outer(o, x) = hand(o, x)
row = [7, 8]
b = Sub.new
outer(b, row)
row.push(9)
p b.d, b.d.equal?(row)
b.mix
p b.d
p row.sum, row.map { |v| v + 1 }

# main's own
def keep(g) = @g = g
list = %w[p q]
keep(list)
list << "r"
p @g
@g = [1, "s"]
p @g, list

# a caller whose parameter an RBS signature types keeps its Array[Integer]
class Seeded
  def initialize(b) = @a = b
  def reset = @a = [1, "s"]
  def set(a)
    @a = a
    a
  end
  def show = @a
end
#: (Array[Integer]) -> bool
def relay(a)
  k = Seeded.new(a)
  hand(k, a)
  k.reset
  p k.show
  true
end
def hand(k, a) = k.set(a)
p relay([1, 2])
