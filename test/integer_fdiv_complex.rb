def divide(x, y)
  p x.fdiv(y)
rescue RangeError => e
  p e.class, e.message
end

begin
  p 2.fdiv(1 + 2i)
rescue RangeError => e
  p e.class, e.message
end

begin
  p (2**70).fdiv(Complex(2, 0))
rescue RangeError => e
  p e.class, e.message
end

divide(1.0, 4)
divide(0, Complex(-1, 0))
divide(2, Complex(1, 2))
divide(2, Complex(2, 0))
divide(2, Complex(0, 0))
divide(2**70, Complex(1, 2))
p 2.fdiv(0)
p 2.0.fdiv(1 + 2i)
