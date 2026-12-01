# Integer#ceildiv is CRuby's -div(0 - other): a Rational, a Float, an object
# that defines coerce and a value held boxed answer as CRuby's, and any
# other argument raises the coercion's TypeError.
p 7.ceildiv(Rational(2, 1))
p 7.ceildiv(2.5)
class N
  def initialize(v) = @v = v
  def coerce(o) = [o, @v]
end
p 7.ceildiv(N.new(2))
x = [7, "a"].first
p x.ceildiv(Rational(3, 2))
[[], nil, :s, "x"].each { |a| begin; 7.ceildiv(a); rescue => e; p [e.class, e.message]; end }
p 7.ceildiv(2), -7.ceildiv(2), 7.ceildiv(-2), (2**70).ceildiv(3), 7.ceildiv(2**70)
