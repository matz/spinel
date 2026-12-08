# Complex::I is the imaginary unit, Complex(0, 1)
p Complex::I
p ::Complex::I
p Complex::I == Complex(0, 1)
p Complex::I.real, Complex::I.imaginary
p Complex::I.real.class
p Complex::I * Complex::I
p 3.0 * Complex::I
p 2 + Complex::I
p Complex::I.abs
p Complex::I.conjugate
p Complex::I.frozen?
z = Complex::I
p z ** 2
p [Complex::I, 1]
p defined?(Complex::I)
p Complex.const_get(:I)
p Complex.const_defined?(:I)
begin
  p Complex::J
rescue NameError => e
  p e.message
end
