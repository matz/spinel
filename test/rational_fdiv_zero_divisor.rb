# Rational#fdiv divides by 0.0 for a zero divisor of either sign and kind, so
# the quotient's sign is the receiver's; the other divisions keep the zero's sign.
def t(n)
  v = yield
  puts "#{n}: #{v.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
def nz = -0.0
def pz = 0.0
def r(a, b) = Rational(a, b)
def bx(i) = [Rational(1, 2), Rational(-1, 2), 3, -3, 1.5, -0.0, 0.0, Rational(0, 1), 0][i]
t(1) { [r(1, 2).fdiv(nz), r(1, 2).fdiv(pz), r(-1, 2).fdiv(nz), r(-1, 2).fdiv(pz), r(0, 1).fdiv(nz), r(0, 1).fdiv(pz)] }
t(2) { [r(1, 2) / nz, r(1, 2) / pz, r(-1, 2) / nz, r(-1, 2) / pz, r(0, 1) / nz] }
t(3) { [r(1, 2).quo(nz), r(1, 2).quo(pz), r(-1, 2).quo(nz), r(0, 1).quo(pz)] }
t(4) { [3.fdiv(nz), 3.fdiv(pz), -3.fdiv(nz), 0.fdiv(nz), 3.fdiv(0), -3.fdiv(0), 0.fdiv(0)] }
t(5) { [3 / nz, 3 / pz, -3 / nz, 0 / nz, 3.quo(nz), -3.quo(pz)] }
t(6) { [1.5 / nz, 1.5 / pz, -1.5 / nz, 0.0 / nz, 1.5.fdiv(nz), 1.5.quo(nz), 1.5 / 0, -1.5.fdiv(0), 1.5.quo(0)] }
t(7) { [bx(0).fdiv(bx(5)), bx(0).fdiv(bx(6)), bx(1).fdiv(bx(5)), bx(0) / bx(5), bx(0).quo(bx(5)), bx(7).fdiv(bx(5))] }
t(8) { [bx(2).fdiv(bx(5)), bx(3).fdiv(bx(5)), bx(2) / bx(5), bx(2).quo(bx(5)), bx(4) / bx(5), bx(4).fdiv(bx(5)), bx(4).quo(bx(8)), bx(2).fdiv(bx(8))] }
t(9) { [r(1, 2).fdiv(0), r(-1, 2).fdiv(0), bx(0).fdiv(bx(8)), bx(1).fdiv(bx(8))] }
t(10) { r(1, 2).fdiv(r(0, 1)) }
t(11) { [r(1, 2).fdiv(2.0), r(1, 2).fdiv(-4), bx(0).fdiv(bx(4)), bx(1).fdiv(bx(3))] }
x = Rational(3, 4)
y = -0.0
p x.fdiv(y), x.fdiv(-y), (-x).fdiv(y), x.fdiv(0), (-x).fdiv(0.0), x.fdiv(2.0), x.fdiv(-2), x.fdiv(Rational(-1, 2))
