# spinel: int64
c = Complex(1, Rational(0, 1)) * -1
p c, c.imaginary, c.arg
d = Complex(Rational(0, 1), 1) * -1
p d, d.real, d.arg
e = Complex(Rational(0, 1), Rational(0, 1)) * -1
p e, e.real, e.imaginary, e.arg

q = Complex(Rational(-4, 1), Rational(-2, 1)) / Complex(Rational(-1, 1), Rational(-3, 1))
p q, q.real, q.real.class, q.imaginary, q.real == 1, q.eql?(Complex(1, -1))

n = Complex(Complex(Rational(2, 1), 1), 1)
p n, n.real, n.real.class
m = Complex(1, Complex(Rational(2, 1), 1))
p m, m.real, m.real.class, m.imaginary, m.imaginary.class
k = Complex(Complex(1, Rational(2, 1)), 1)
p k, k.real, k.imaginary, k.imaginary.class

w = Complex(Rational(1, 1), 0)
x = [Rational(1, 2), 3][0]
r = w / x
p r.real == 2, r.imaginary, r.imaginary.class

v = Complex(Rational(1, 1), Float::INFINITY)
y = [Rational(2, 1), 3][0]
z = v / y
p z.real == 0.5, z.real.class == Float || z.real.class == Rational, z.imaginary

r0 = Rational(0, 1)
a = Complex(-1, r0)
p a.conjugate, a.conjugate.imaginary, a.conjugate.arg
p(-a, (-a).imaginary, (-a).arg)
b = Complex(r0, 1)
p(-b, (-b).real, (-b).arg)
c = Complex(r0, r0)
p(-c, c.conjugate, (-c).arg, c.conjugate.arg)
p Complex(1, 0).conjugate, Complex(1, 0).conjugate.arg, -Complex(0, 0), (-Complex(0, 0)).arg
p Complex(1, 0.0).conjugate, Complex(0.0, 0.0).conjugate, -Complex(0.0, 0.0), (-Complex(0.0, 0.0)).arg
p Complex(2, Rational(3, 1)).conjugate, -Complex(Rational(2, 1), 3)
d = Complex(Rational(2, 1), r0)
p d - d, (d - d).arg, d - Complex(2, 0), (d - Complex(2, 0)).arg
p a.rectangular, (-a).rectangular, a.conjugate.rect
p a.polar[1], a.conjugate.polar[1], (-a).polar[1]
x = [Complex(-1, r0), 3][0]
p x.conjugate, -x, x.conjugate.arg, (-x).imaginary

c = Complex(Rational(1, 1), Rational(0, 1)) / -1
p c, c.imaginary, c.arg
d = Complex(Rational(0, 1), 0) / Complex(-1, -1)
p d, d.real, d.imaginary, d.arg, d.polar[1]
e = Complex(Rational(0, 1), Rational(0, 1)) / -1
p e.arg, e.polar[1]
p Complex(0, 0) / -1, (Complex(0, 0) / -1).arg
p (Complex(0.0, 0.0) / -1).arg
p (Complex(Rational(0, 1), Rational(0, 1)) / Complex(-1, 0)).arg

big = Complex(Rational(1, 1), 0)
bq = [Rational(2**53, 1), 3][0]
br = big / bq
p br.imaginary, br.imaginary.class, br.to_f

hr = [Rational(1, 2), "s"].first
p Complex(0, -2).quo(hr), Complex(0, 0).quo(hr), Complex(0, 3).quo(hr), Complex(-2, -2).quo(hr)
p Complex(2**53 - 1, -2).quo(hr)
hz = [Complex(2**53 - 1, -2), "s"].first
p Rational(0, 1) / hz, [Rational(0, 1), "s"].first.quo(hz)
hy = [Complex(2**53 + 1, 2**53 + 1), "s"].first
p [Rational(0, 1), "s"].first.quo(hy)
p Complex(Rational(0, 1), 0) / hz
p Complex(-2, -0.0).quo(hr).imaginary.to_s

tiny = Complex(1, 0)
600.times { tiny = tiny / Complex(2, 0) }
tz = Complex(Rational(0, 1), 0) / tiny
p tz, tz.real, tz.real.class, tz.imaginary, tz.imaginary.class

[
  -> { Complex(1, 2) / Complex(0, 0) },
  -> { Complex(1, 2) / Rational(0, 1).to_c },
  -> { Complex(1, 2) / Rational(0, 1).i },
  -> { Complex(1, 2).quo(Complex(0, 0)) },
  -> { Complex(1, 2).quo(Rational(0, 1).to_c) },
  -> { Complex(1, 2).quo(Rational(0, 1).i) },
  -> { Rational(1, 1) / Complex(0, 0) },
  -> { Rational(1, 1) / Rational(0, 1).to_c },
  -> { 1 / Rational(0, 1).to_c },
  -> { 1.0 / Rational(0, 1).to_c },
  -> { [Complex(1, 2), "s"].first / [Rational(0, 1).to_c, "s"].first },
  -> { [Complex(1, 2), "s"].first / [Rational(0, 1).i, "s"].first },
  -> { Complex(1, 2) / [Rational(0, 1).to_c, "s"].first },
  -> { Complex(Rational(1, 1), Rational(2, 1)) / [Rational(0, 1), "s"].first },
  -> { Complex(1, 2) / 0 },
  -> { Complex(1, 2).quo(0) },
  -> { Complex(1.0, 0) / 0 },
  -> { Complex(1.0, 0).quo(0) },
  -> { Complex(Rational(1, 1), 2.0) / 0 },
  -> { Complex(Rational(1, 1), 2.0) / Rational(0, 1) },
  -> { Complex(Rational(1, 1), Rational(2, 1)) / 0 },
  -> { Complex(Rational(1, 1), Rational(2, 1)).quo(Rational(0, 1)) },
  -> { Complex(1.0, 2.0) / Rational(0, 1).to_c },
  -> { Complex(1.0, 2.0).quo(Rational(0, 1).to_c) },
].each do |fn|
  begin
    p fn.call
  rescue ZeroDivisionError => e
    p [e.class, e.message]
  end
end
p Complex(1, 2) / Complex(0.0, 0), Complex(1, 2).quo(Complex(0.0, 0))
p Complex(1, 2) / [Complex(0.0, 0), "s"].first
p Complex(1, 2) / Complex(Rational(0, 1), 0.0)
p Complex(1.0, 2.0) / [Rational(0, 1), "s"].first
p Complex(1.0, 2.0) / Rational(0, 1), Complex(1.0, 2.0).quo(Rational(0, 1))
p Complex(1.0, 2.0) / 0, Complex(1.0, 2.0).quo(0)
p Complex(0.0, 0.0) / 0, Complex(0.0, 0.0).quo(Rational(0, 1))

def tdiv(c, r) = c / r
def tquo(c, r) = c.quo(r)
tf = Complex(1.0, 2.0)
tz = Rational(0, 1)
p tdiv(tf, tz), tquo(tf, tz), tquo(tf, 0), tdiv(tf, 0), tquo(tf, 0.0)
[Complex(1, 2), Complex(Rational(1, 1), 2)].each do |tc|
  [0, Rational(0, 1)].each do |d|
    begin
      p tquo(tc, d)
    rescue ZeroDivisionError => e
      p e.class
    end
  end
end
