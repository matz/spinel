# Only an exact imaginary zero converts to Float.
p 1.coerce(Complex(2, 0))
p 3.coerce(Complex(-2.5, 0))
begin
  p 1.coerce(Complex(2, 1))
rescue RangeError => e
  p e.message
end
begin
  p 1.coerce(Complex(2, 0.0))
rescue RangeError => e
  p e.message
end
