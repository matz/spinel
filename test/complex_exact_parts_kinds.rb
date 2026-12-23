# spinel: int64
# spinel: gc-stress
# The parts of a Complex keep their kinds, Integer, Rational or Float, as
# CRuby's do: each operation follows complex.c (f_add, f_mul, f_quo,
# f_divide, rb_complex_pow), typed and boxed.
p Complex(1, Rational(3,4)), Complex(Rational(3,4), 1), Complex(Rational(-3,4), Rational(-1,2))
puts Complex(1, Rational(3,4)).to_s, Complex(Rational(-3,4), Rational(-1,2)).to_s
p Complex(1,2)/Complex(3,4), Complex(1,2)/2, Complex(4,8)/2, Complex(1,2).quo(3)
p Complex(1,2)**-1, Complex(1,2)**-2, Complex(2**60, 3)*Complex(1,0), Complex(2**60+1, 1)
p Complex(1, -0.0), Complex(1, 2.0), Complex(1,2.0)+Complex(1,1), Complex(1,2)==Complex(1.0,2), Complex(1,2).eql?(Complex(1.0,2))
p Complex(Rational(1,2), 1) == Complex(0.5, 1), Complex(Rational(1,2),1).eql?(Complex(0.5,1)), Complex(Rational(1,2),1).hash == Complex(0.5,1).hash
p Complex(Rational(1,2), 1) * Complex(1.0, 0), Complex(Rational(1,2), 1) + Complex(1.0, 0)
p Complex(Rational(1,2), 1).abs, Complex(Rational(3,4), 1).abs2, Complex(1,2)**Rational(1,2), Complex(Rational(1,2),Rational(1,3)).polar
p Rational(3,4).i, Rational(2,1).i, Rational(3,4).to_c, Complex(3,4).to_r rescue p $!
p Complex(Rational(1,2), 0).to_r, Complex(Rational(1,2), 0).to_i rescue p $!
p Complex(Rational(1,2), Rational(1,3)).numerator, Complex(Rational(1,2), Rational(1,3)).denominator, Complex(Rational(1,2), Rational(1,3)).rectangular
p Marshal.dump(Complex(Rational(1,2), 3)).bytes.size, Marshal.load(Marshal.dump(Complex(Rational(1,2), 3)))
p Complex(1,2) * Rational(1,2), Rational(1,2) * Complex(1,2), Complex(1,2) - Rational(1,2), 2 * Complex(1, Rational(1,2)), Complex(1,2).fdiv(2)
p Complex(Rational(1,2),0)**2, Complex(0,Rational(1,2))**3, Complex(2,3)**3, Complex(Rational(1,2),1)**2, Complex(1,0)**-1, Complex(0,2)**-1
p Complex(1,2)*Complex(1,0), Complex(Rational(1,2),1)*Complex(1,0), Complex(1,2)*Complex(Rational(1,1),0)
p Complex(1,2)+Complex(0,-0.0), Complex(0,1)+Complex(-0.0, 1), Complex(1,2).conj, -Complex(1,Rational(1,2))
p Rational(3,4).i, Rational(2,1).i, Rational(3,4).to_c, Complex(3,4).abs, Complex(3,0).abs, Complex(Rational(3,4),0).abs, Complex(1,1).abs2, Complex(1.0,1).abs2
p Complex(1,2).real, Complex(Rational(1,2),2).real, Complex(Rational(1,2),2).imaginary, Complex(1,2).hash == Complex(1,Rational(2,1)).hash, Complex(1,2) == Complex(1,Rational(2,1))
p Complex(1, 2) / Complex(1, 0), Complex(Rational(1,2), 1) / 2, Complex(1,2) / Rational(1,2), Complex(1.0, 2)/0 rescue p $!
p Complex(1, 2).quo(Complex(0,1)), Complex(1, Rational(1,2)) - 1, Complex(1, Rational(1,2)) + Complex(0.5, 0)
def b(x) = [x, "s"].first
c1 = b(Complex(1, 2)); q = b(Rational(1, 2)); c2 = b(Complex(Rational(3, 4), 1))
p c1 * q, q * c1, c1 / q, c1 + q, c1 - q, q + c1, q - c1, q / c1
p c2 * c1, c2 + c1, c2 / c1, c1 / c2, c2 ** 2, c2 ** -1, c1 ** -2
p c2.real, c2.imaginary, c2.abs2, c2.rect, c2 == Complex(0.75, 1), c2.eql?(Complex(0.75, 1))
p c1 / 2, c1 * 2, 2 * c1, c1 / b(2), c1 * b(2), b(2) * c1, b(3) / c1
p Complex('1/2+3i'), Complex('1/2+3/4i'), '1/2'.to_c, '3/4i'.to_c, Complex('2/4')
p({ Complex(1, 2) => 1, Complex(1, Rational(2, 1)) => 2, Complex(1.0, 2) => 3 }.size)
p [Complex(1, 2), Complex(1, Rational(2, 1))].uniq.size
p Complex(Float::NAN, 1), Complex(1, -0.0) * 2, Complex(-0.0, 1) + Complex(0, 1)
p Complex(Rational(-1, 2), Rational(-3, 4)), Complex(Rational(-1, 2), Rational(-3, 4)).to_s
p Marshal.load(Marshal.dump(Complex(Rational(1, 2), Rational(-3, 4)))), Marshal.load(Marshal.dump(b(Complex(1, 2))))
p 2 ** Complex(1, 0), Complex(2, 0) ** Complex(2, 0), Complex(1, 1) ** 2, Complex(1, 1) ** -2, Complex(-1, 1) ** 3
p Complex(1, 2).fdiv(Complex(1, 1)), Complex(Rational(1, 2), 1).fdiv(2), Complex(Rational(1, 2), 1).to_c
p Complex(3, 4).polar, Complex(Rational(1, 2), 0).abs, Complex(0, Rational(-1, 2)).abs, Math.sqrt(Complex(-4, 0)) rescue p $!
p Complex(1, 2).numerator, Complex(Rational(1, 2), Rational(1, 3)).numerator, Complex(Rational(1, 2), 1).denominator
p Complex(Rational(1, 2), 0).to_r, Complex(Rational(3, 2), 0).to_i rescue p $!
p Complex(Rational(1, 2), 0).to_f, Complex(Rational(1, 2), 1).conj, -Complex(Rational(1, 2), 1)
p Rational(1, 2) == Complex(Rational(1, 2), 0), Complex(Rational(1, 2), 0) == Rational(1, 2), Complex(1, 0) == 1
p Complex(2**62, 0) / 2
p Complex(1, 2) * 0.5, 0.5 * Complex(Rational(1, 2), 1), Complex(Rational(1, 2), 1) * 0.5
z = Complex(1, 2); z *= Rational(1, 3); p z
z = Complex(1, 2); z /= 3; p z
case Complex(Rational(1, 2), 0) when Rational(1, 2) then p :hit else p :miss end
p Complex::I * Complex::I, 3ri, 2i * 3ri
# a boxed Complex against a Float compares as Floats (f_eqeq_p)
a = 2**62 + 1
c = b(Complex(a, 0)); f = b(a.to_f)
p c == a.to_f, c == f, Complex(a, 0) == f, f == c, a.to_f == Complex(a, 0), c == a, c == b(a + 1)
