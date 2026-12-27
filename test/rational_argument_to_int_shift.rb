# spinel: int64
# With a to_int on Rational alone, a Complex converts as before; ahead of the def, a Rational does.
def t = (yield rescue [$!.class, $!.message])
def draws = [t { rand(7r/2).class }, t { rand(Complex(3, 0)).class }, t { 5 << (7r/2) }, t { (2**70) >> (7r/2) }]
p draws
class Rational; def to_int = 1; end
p draws
[Complex(3, 0), Complex(3, 1), 7r/2, 2.5, Object.new].each do |x|
  p t { (2**70) >> x }, t { (2**70) << x }, t { "ab" * x }, t { [5, 6, 7, 8].first(x) }
end
p t { (2**70) >> Object.new }, t { (2**70) >> Complex(3, 0) }, t { 5 >> [Complex(3, 1), 1][0] }
