# An array pattern on an object whose #deconstruct takes only optional parameters
class Pt
  def initialize(x, y) = (@x, @y = x, y)
  def deconstruct(scale = 1) = [@x * scale, @y * scale]
end

class Kw
  def deconstruct(extra: nil, **) = extra ? [extra] : [:a, :b, :c]
end

case Pt.new(1, 2)
in [a, b] then p [a, b]
end
case Kw.new
in [first, *rest] then p first, rest
end
r = (Pt.new(3, 4) in [3, Integer])
p r
v = [Pt.new(5, 6), 1][0]
case v
in [x, y] then p x + y
end

# defaults that read the object: one the compiler holds by value, and boxed ones
class Val
  def initialize(x) = @x = x
  def deconstruct(a = @x) = [a]
end
case Val.new(7)
in [a] then p a
end
class Rd
  attr_accessor :x
  def initialize(x) = @x = x
  def deconstruct(a = @x, b: x + 1) = [a, b]
end
[Rd.new(7), Val.new(8), 3].each do |o|
  case o
  in [a, b] then p [a, b]
  in [a] then p [a]
  else p :no
  end
end
