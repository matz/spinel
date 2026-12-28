# An object of a subclass of Numeric as an operand, converted by a method of
# the reopened Numeric: an index, a count, a String operand, an Array one.
class Numeric
  def to_int = size_of_it
  def to_str = "n#{size_of_it}"
  def to_ary = [size_of_it, :ary]
  def to_hash = { size: size_of_it }
  def size_of_it = 2
end

class Two < Numeric; end

class Held < Numeric
  def initialize(k) = @k = k
  def size_of_it = @k
end

def maybe(flag) = flag ? Held.new(1) : nil

list = [10, 20, 30, 40]
two = Two.new
held = Held.new(3)
p list[two], list[held], list[Two.new], list[Held.new(1)]
p list.first(two), list.first(Held.new(3)), list.rotate(held)
p list.fetch(two), list.values_at(two, held), list[two, Held.new(1)]
p "abc" * two, "abc" * Held.new(1), "abcd"[held], "abcd"[Two.new]
p "a" + two, "a" + Held.new(7), "xn2x".include?(two), "xn7x".index(Held.new(7))
p [0] + two, [0] + Held.new(5), [0].concat(Held.new(6)), [2, 9] & Two.new
p({ a: 1 }.merge(two), { a: 1 }.merge(Held.new(8)))
p list[maybe(true)]
begin
  p list[maybe(false)]
rescue TypeError => e
  puts e.message
end
a = Array.new(two, 0)
a[Held.new(3)] = 1
p a
