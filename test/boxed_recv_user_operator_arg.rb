# A boxed receiver that holds a Bag or an Integer calls Bag's operator with
# an Integer, where another call passes a String: the operator runs for
# both kinds of operand.
class Bag
  attr_reader :n, :seen

  def initialize
    @n = 0
    @seen = []
  end

  def note(v)
    @n += 1
    @seen << v.class.name
    self
  end

  def <<(v) = note(v)
  def +(v) = note(v)
  def -(v) = note(v)
  def *(v) = note(v)
  def %(v) = note(v)
  def <=>(v) = note(v).n
  def <(v) = note(v).n > 0
end

class Holder
  attr_reader :x

  def initialize(c)
    @x = c ? Bag.new : 5
  end

  def shl(v) = @x << v
  def add(v) = @x + v
  def sub(v) = @x - v
  def mul(v) = @x * v
  def mod(v) = @x % v
  def cmp(v) = @x <=> v
  def lt(v) = @x < v
end

h = Holder.new(true)
h.shl(1)
h.add(2)
h.sub(3)
h.mul(4)
h.mod(5)
p h.cmp(6), h.lt(7)
p h.x.n, h.x.seen

i = Holder.new(false)
p i.shl(1), i.add(2), i.sub(3), i.mul(4), i.mod(3), i.cmp(6), i.lt(7)

b = Bag.new
b << "a"
b + "b"
b - "c"
b * "d"
b % "e"
p b <=> "f", b < "g"
p b.n, b.seen
