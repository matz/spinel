# A method only the subclasses define, called on an object held as their
# base (`# @rbs @s: Shape`), answers what those methods answer: an Integer
# every one of them returns stays an Integer (the call was boxed, and so
# was every local it reached), and the other answers keep their own types.

class Shape
  def initialize(n) = @n = n
end

class Circle < Shape
  def area(k) = @n * k
  def name = "circle"
  def ratio = @n / 2.0
  def mixed = @n
  def maybe = @n > 1 ? @n : nil
end

class Square < Shape
  def area(k) = @n + k
  def name = "square"
  def ratio = @n * 1.5
  def mixed = "sq#{@n}"
  def maybe = @n
end

class Holder
  # @rbs @s: Shape

  attr_reader :s

  def initialize(s) = @s = s
end

def area_sum(hs, k)
  t = 0
  hs.each { |h| t += h.s.area(k) & 0xff }
  t
end

hs = [Holder.new(Circle.new(3)), Holder.new(Square.new(4))]
p area_sum(hs, 10)
p hs.map { |h| h.s.name.upcase }
p hs.map { |h| h.s.ratio + 1 }
p hs.map { |h| h.s.mixed }
p hs.map { |h| h.s.maybe }
p [Holder.new(Circle.new(1))].map { |h| h.s.maybe }

# the base's own object has no such method
begin
  Holder.new(Shape.new(5)).s.area(1)
rescue NoMethodError => e
  p e.name
end

# a writer's call answers its argument, `&.` answers nil for a nil
# receiver, and a nil answer passed straight to a block keeps its nil
class Circle
  def w=(v)
    @w = v
    1
  end
end

class Square
  def w=(v)
    2
  end
end

class Holder
  def put(v) = (@s.w = v)
  def safe_area = @s&.area(2)
end

def yield_maybe(h) = yield(h.s.maybe)

p Holder.new(Circle.new(1)).put("str")
p Holder.new(Square.new(1)).put(3.5)
p hs.map(&:safe_area)
p [Holder.new(Circle.new(1)), Holder.new(Square.new(2))].map { |h| yield_maybe(h) { |v| v } }

# an Integer answer beside a Bignum one: each answer as it is
class Gauge; end
class Small < Gauge
  def level(k) = k
end
class Huge < Gauge
  def level(k) = 1208925819614629174706176 + k
end
class GaugeBox
  # @rbs @g: Gauge

  attr_reader :g

  def initialize(g) = @g = g
end
p GaugeBox.new(Small.new).g.level(1), GaugeBox.new(Huge.new).g.level(1)
