# What Numeric's methods answer for a subclass, in a program with more subclasses than one set of classes keeps.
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
end
class Res
  attr_reader :v
  def initialize(v) = @v = v
  def floor(ndigits = 0) = Res.new(v.floor)
  def show = "res #{v}"
end
class N1 < Numeric; end
class N2 < Numeric; end
class N3 < Numeric; end
class N4 < Numeric; end
class N5 < Numeric; end
class N6 < Numeric; end
class N7 < Numeric; end
class N8 < Numeric; end
class N9 < Numeric; end
class N10 < Numeric; end
class N11 < Numeric; end
class N12 < Numeric; end
class N13 < Numeric; end
class N14 < Numeric; end
class N15 < Numeric; end
class N16 < Numeric; end
class N17 < Numeric; end

p [N1.new, N2.new, N3.new, N4.new, N5.new, N6.new, N7.new, N8.new, N9.new, N10.new, N11.new, N12.new, N13.new, N14.new, N15.new, N16.new, N17.new].size
p((-Num.new(3)).show)
p((+Num.new(3)).show)
p((Num.new(7) % Num.new(2)).show)
p Num.new(5).nonzero?.show
