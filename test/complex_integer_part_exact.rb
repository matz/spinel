# spinel: int64
# An Integer part of a Complex is held exactly past 2**53: reading,
# printing, comparing and + - * keep every digit. A result no 64-bit part
# and no double holds is the rounded double, where CRuby has a Bignum part,
# so none is pinned here.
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
p Complex(2, 0) ** 100, (Complex(2, 0) ** 100).real
p a.i
m = ARGV.size + 4611686018427387904
p Complex(m, 0) * 2, Complex(m, 0) * 4, (Complex(m, 0) * 4).real
p Complex(1, 2) * Complex(3, 4), Complex(3, 4).abs, Complex(3, 4).abs2
p Complex(1.5, a) + 1, Complex(1.5, a) - 1
p Complex(2**31, 2**31).abs2, Complex(-(2**31), 2**31).abs2
p (Complex(2, 0) ** 1024).real.to_f, (Complex(2, 0) ** 1025).real.to_f
p Complex(ARGV.size + 2**62, 0).conjugate, -Complex(ARGV.size + 2**62, 1)

# each way of building a Complex keeps an Integer part exact
def part(x) = [x, 2.5, nil][0]
[ARGV.size + 2**60, ARGV.size + 2**60 + 1].each do |n|
  [
    Complex.rect(n, 1), Complex.rect(1, n), Complex.rect(part(n), 2.0), Complex.rect(part(2.5), part(n)),
    Complex.polar(n), Complex.polar(n, 0), Complex.polar(n, Math::PI), Complex.polar(n, Math::PI / 2), Complex.polar(part(n), 0),
    Complex(n.to_s), Complex(n.to_s + "+1i"), n.to_s.to_c,
    Marshal.load(Marshal.dump(Complex(n, 1))), Complex(n, 1).numerator, Complex(n, 0.5).numerator,
  ].each { |z| p z }
end
p Complex(2.0**60, 1).numerator
p Complex("1180591620717411303424")

def may(x) = [x, nil][ARGV.size]
def show = (p yield) rescue (p $!.class)
m = ARGV.size + 2**60 + 1
show { Complex.rect(may(m), 1) }
show { Complex(may(m)) }
show { Complex(1, may(m)) }
show { Complex(1i, may(m)) }
show { Complex(may(m), 1i) }
show { Complex("9007199254740993+9007199254740993i") }
show { "-9007199254740993i".to_c }

# a factor past 2**53 multiplies a Float part too
p may(Complex(1.5, 2)) * may(2**63), Complex(1.5, 2) * may(2**63)
# a Float on the left of == and !=
p 1e20 == Complex(1, 0), 1e20 != Complex(1, 0)
# Complex.polar of a Bignum
big = 2**64
p Complex.polar(big), Complex.polar(big, 0)
# a quotient with a part past 2**53 is the double nearest it
q = may(Complex(2**62, 4)) / 1r
p q.real == 2**62, q.imaginary == 4
# eql?, uniq, - and Hash keys take the exact part, as == does
z = Complex(-9007199254740993 - ARGV.size, 1)
w = z + 1
p z.eql?(w), z == w, [z, w].uniq.size, ([z, w] - [w]).size
h = { z => 1 }
p h[w], h[z], h[Complex(-9007199254740993, 1)], may(z).eql?(may(w))
# a result no part holds exactly is rounded, never an error
x = Complex(1, 0)
28.times { x *= Complex(3, 4) }
p (Complex(3, 4) ** 28).abs, x.abs, (Complex(3, 4) ** 40).abs2 > 1e55
# an Integer part has no -0
p (Complex(5, 0) / -1).to_s, Complex(5, 0) / -1

# a quotient the divisor divides is exact
[Complex(2**53 + 1, 0), Complex(2**62 + 1 + ARGV.size, 3), Complex(2**53 + ARGV.size, 0)].each do |v|
  p v / 1 == v, v / -1 == -v, (v * 2) / 2 == v, v.quo(1) == v, v / Complex(1, 0) == v, may(v) / 1 == v
  p v / 1 - v, (v / 1).eql?(v), (v / 1).hash == v.hash, { v => 1 }[v / 1]
end
p Complex((2**60 + 1) * 5, 10) / Complex(5, 0) == Complex(2**60 + 1, 2)
# a rounded quotient compares as its Float does
r = Complex(2**53 + 1, 0) / 1r
p r == Complex(2**53 + 1, 0)
p r - (2**53 + 1) == 0
# Marshal keeps a rounded part rounded
b = Complex(may(-9223372036854775809), 0)
p (Marshal.load(Marshal.dump(b)) + 1).real == -(2**63)
p Marshal.load(Marshal.dump(Complex(2**60 + 1 + ARGV.size, 2**53 + 1))) + 1

# leading zeros of a String take no room from the digits
p "000000000000000000000000000000009007199254740993".to_c
p "-0_000_000_000_000_000_000_000_000_009_007_199_254_740_993i".to_c
# *= by a typed Integer keeps its digits
q = Complex(1, 0)
k = 2**62 + 1 + ARGV.size
q *= k
p q
# a Complex first argument with a Float imaginary part keeps the real one
p Complex(Complex(2**62 + 1 + ARGV.size, 1.0), 1).real
# the Rational readers take the exact part
e = Complex(2**62 + 1 + ARGV.size, 0)
p e.to_r, e.rationalize, e.rationalize(Rational(1, 2)), Rational(e)
p may(e).to_r, may(e).rationalize, Rational(may(e))
# a Bignum part CRuby dumped loads as its Float
p Marshal.load([4, 8, 85, 58, 12, 67, 111, 109, 112, 108, 101, 120, 91, 7, 108, 43, 10, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 105, 6].pack("C*")).real.to_f

# a product part stays exact where the rounded factor meets an exact zero
g = 2**60 + 1 + ARGV.size
s = Complex(g, Complex(1, 0) / Complex(3, 0))
p (s * Complex(1, 0)).real == g, (Complex(0, 1) * s).imaginary == g
# a Complex argument with a Float real part keeps the exact imaginary one
p Complex(Complex(1.0, g), 1).imag, Complex(Complex(-0.0, g), 1).real
# a rounded quotient stays rounded through Complex() and a later product
c = Complex(1i, Complex(2**62 + 1 + ARGV.size, 0) / Complex(2**62 + ARGV.size, 0))
p (c * g).imaginary == 2**61 + 2
t = may(Complex(2**53 - 1 + ARGV.size, 0)) / may(Rational(3, 2))
p (t * 3).real == 2**54 - 1
# a String part and the same Integer hash alike
p Complex("4611686293305294849").hash == Complex(4611686293305294849, 0).hash
