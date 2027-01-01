# What Numeric's methods answer for a subclass has the methods of its own class.
class Res
  attr_reader :v
  def initialize(v) = @v = v
  def floor(ndigits = 0) = Res.new(v.floor)
  def show = "res #{v}"
end

class Num < Numeric
  attr_reader :v
  def initialize(v) = @v = v
  def coerce(other) = [Num.new(other), self]
  def -(other) = Res.new(v - other.v)
  def *(other) = Num.new(v * other.v)
  def /(other) = Res.new(v / other.v)
  def <(other) = v < (other.is_a?(Integer) ? other : other.v)
  def ==(other) = v == (other.is_a?(Integer) ? other : other.v)
  def show = "num #{v}"
  def minus = (-self).show
end

p((-Num.new(3)).v)
x = -Num.new(4)
p x.show, x.class
p((+Num.new(3)).show)
p Num.new(5).nonzero?.show, Num.new(0).nonzero?
p Num.new(-3).abs.show, Num.new(3).abs.show
p Num.new(6).minus

class Int < Num
  def *(other) = Int.new(v * other.v)
  def -(other) = Int.new(v - other.v)
  def /(other) = Int.new(v / other.v)
  def floor(ndigits = 0) = self
  def show = "int #{v}"
end
p((Int.new(7) % Int.new(2)).show)
p Int.new(7).divmod(Int.new(2)).map { |e| e.show }
p [Int.new(2), 4, 1.5].map { |e| -e }.map { |e| e.is_a?(Num) || e.is_a?(Res) ? e.show : e }
