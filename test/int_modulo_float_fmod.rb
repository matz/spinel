# spinel: int64
# Integer#modulo(Float) and Float#modulo(Rational) answer what % answers
p 1000000000000000001.modulo(0.7)
p (2**62 + 1).modulo(1.5)
p 1000000000000000001 % 0.7
p 7.modulo(-2.5)
p -7.modulo(2.5)
p 5.modulo(Float::INFINITY)
p -5.modulo(Float::INFINITY)
p 1.5.modulo(1/2r)
p 1000000000000000001.0.modulo(7/10r)
p 1000000000000000001.0 % (7/10r)
begin
  p 5.modulo(0.0)
rescue ZeroDivisionError => e
  p e
end
