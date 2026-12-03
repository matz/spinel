# Integer#ceildiv on an Integer whose local may hold another kind too is
# still CRuby's -div(0 - other): an argument that is not a number raises the
# coercion's TypeError rather than dividing by a 0 it was read as.
x = 7
x = "s" if ARGV.size > 99
[nil, :s, [], "x", true, {}].each do |a|
  x.ceildiv(a)
rescue => e
  p [e.class, e.message]
end
class N
  def initialize(v) = @v = v
  def coerce(o) = [o, @v]
end
p x.ceildiv(N.new(2))
p x.ceildiv(Rational(2, 1)), x.ceildiv(Rational(3, 2)), x.ceildiv(2.5)
p x.ceildiv(2), x.ceildiv(-2), x.ceildiv(2**70)
begin
  x.ceildiv(0)
rescue => e
  p [e.class, e.message]
end
b = 2**70
b = "s" if ARGV.size > 99
p b.ceildiv(3)
begin
  b.ceildiv(nil)
rescue => e
  p [e.class, e.message]
end
