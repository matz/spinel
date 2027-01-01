require_relative "numnew"
p NumNew.rational(3, 6), NumNew.rational(1, -2), NumNew.rational(4, 2)
p NumNew.rational(1.5, 2), NumNew.rational(Rational(3, 4), 2)
begin
  NumNew.rational(1, 0)
rescue ZeroDivisionError => e
  p e.message
end
p NumNew.complex_value(1, 2.5), NumNew.complex_value(-2.5, -3)
p NumNew.complex_value(Rational(1, 2), Rational(3, 4))
p NumNew.rational(18_446_744_073_709_551_616, 3)
p NumNew.fraction(-384, -576), NumNew.pair(3, -6)
p NumNew.fraction(0, 4), NumNew.pair(18_446_744_073_709_551_616, 3)
begin
  NumNew.fraction(1, 0)
rescue ZeroDivisionError => e
  p e.message
end
