# spinel: int64
# An Integer part of a Complex is held exactly past 2**53: reading,
# printing, comparing and + - * keep every digit. A product that no 64-bit
# part holds is a RangeError, which CRuby's Bignum parts do not have
# (complex_int_part_past_int64 has those).
a = ARGV.size + 2**62 + 1
c = Complex(a, 3)
p c, c.real, c.imaginary, c.rectangular
p c.real.class, c.real == a
p c + 1, c - 1, -c, c.conjugate, c - c
p c * 1, c * -1, 1 * c, Complex(a, 0) * Complex(1, 0)
p Complex(a, 0).real.to_s, Complex(a, 0).to_s
p c == Complex(a, 3), c == Complex(a + 1, 3), c.eql?(Complex(a, 3))
p Complex(a, 0) == a, Complex(a, 0) == a.to_f
b = ARGV.size + 2**53 + 1
p Complex(b, 0).real, Complex(b, 0) + 1, Complex(b, 0).to_i, Complex(b, 0).to_i + 1
p Complex(b, b) * Complex(1, 1)
p a.i
m = ARGV.size + 4611686018427387904
p Complex(1, 2) * Complex(3, 4), Complex(3, 4).abs, Complex(3, 4).abs2
p Complex(1.5, a) + 1, Complex(1.5, a) - 1
p Complex(ARGV.size + 2**62, 0).conjugate, -Complex(ARGV.size + 2**62, 1)
