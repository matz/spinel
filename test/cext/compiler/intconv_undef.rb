require_relative "intconv"
class Rational
  undef_method :to_int
end
p IntConv.check(7r / 2), IntConv.check(Complex(3, 0))
begin
  IntConv.convert(7r / 2)
rescue TypeError => e
  p e.message
end
