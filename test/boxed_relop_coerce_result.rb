# A number read from a mixed Array or Hash, compared with an object that has a #coerce, answers what the pair's
# operator does.
class Op
  def initialize(name = nil) = @name = name
  def coerce(other) = [Pair.new(other), self]
end

class Pair
  def initialize(other) = @other = other
  def <=(o) = :le
  def <(o) = [:lt, @other]
  def >(o) = "gt#{@other}"
  def >=(o) = nil
end

x = [1, 2.5, 2**70, "s", nil]
p x[0] <= Op.new, x[1] <= Op.new, x[2] <= Op.new
p x[0] < Op.new, x[1] < Op.new, x[2] < Op.new
p x[0] > Op.new, x[1] > Op.new, x[2] > Op.new
3.times do |i|
  p x[i] >= Op.new
rescue ArgumentError => e
  p e.message
end
p x[0] <= 1, x[1] < 1, x[3] < "t"
[3, 4].each do |i|
  p x[i] <= Op.new
rescue ArgumentError, NoMethodError => e
  p e.class, e.message
end

# the operand is the second of the pair, whatever the calls name
class Swap
  def coerce(other) = [self, other]
  def <=(o) = o
  def le(o) = "le#{o}"
  alias < le
end
p x[0] <= Swap.new, x[1] <= Swap.new, x[0] < Swap.new, x[1] < Swap.new

# beside a class whose operator answers a bool
class Size
  attr_reader :size
  def initialize(size) = @size = size
  def coerce(other) = [Size.new(other), self]
  def <=(o) = @size <= o.size
  def >(o) = @size > o.size
end
y = [1, Size.new(3), 2.5]
p y[0] <= Size.new(2), y[1] <= Size.new(2), y[2] > Size.new(2)
p y[0] <= Op.new, y[2] <= Swap.new, y[1] <= Size.new(3)

def le(a, b) = a <= b
p le(x[0], Op.new), le(x[1], Swap.new), le(3, 4), le("a", "b"), le(y[1], y[1])

h = { a: 1, b: 2.5, c: "x" }
p h[:a] <= Op.new, h[:b].send(:<, Op.new), h[:a]&.>(Op.new)
p x.first(2).map { |n| n <= Op.new }
held = x[0].method(:<=)
p held.call(Op.new)
v = x[1] <= Op.new
p v, "#{v}"

# a comparison read for its truth alone
p :if if x[0] <= Op.new
p (x[1] < Op.new ? :then : :else), !(x[0] <= Op.new)
p((x[0] <= Op.new) && :value, x[0] <= Op.new || :other)
