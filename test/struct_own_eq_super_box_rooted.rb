# spinel: gc-stress
# super from a Struct's own == and eql?: a Range or Rational member is boxed
# into a cell of its own, which must outlive the boxing of the other object's
class S < Struct.new(:r, :q)
  def ==(x) = super
  def eql?(x) = super
end
a = S.new(1..5, Rational(1, 3))
b = S.new(1..5, Rational(1, 3))
c = S.new(1..5, Rational(2, 3))
n = 0
2000.times do
  n += 1 if a == b
  n += 1 if a.eql?(b)
  n += 1000 if a == c || a.eql?(c)
end
p n
