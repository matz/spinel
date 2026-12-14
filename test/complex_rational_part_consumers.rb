# a boxed Rational, as a part of a Complex now is, where a Float was taken
require "stringio"
def bx(v) = [v, "s"][0]
def t(n)
  p [n, yield]
rescue => e
  p [n, e.class]
end
r = bx(Complex(3r, 4r).real)
t(1) { format("%*d", r, 5) }; t(1) { format("%.*f", r, 1.23456) }; t(1) { format("%-*d|", r, 5) }; t(1) { format("%0*d", r, 5) }
t(1) { format("%*s", r, "a") }; t(1) { format("%.*s", r, "abcdef") }; t(1) { format("%.*d", r, 5) }; t(1) { format("%.*e", r, 1.5) }; t(1) { format("%.*g", r, 1.23456) }; t(1) { format("%10.*f", r, 1.5) }
t(2) { bx(10)[bx(Rational(1, 1))] }
t(3) { a = []; bx([1, 2]).cycle(bx(Rational(2, 1))) { a << _1 }; a }
t(3) { a = []; bx([1.5]).cycle(r) { a << _1 }; a }
t(3) { a = []; bx(["a"]).cycle(r) { a << _1 }; a }
t(3) { a = []; bx([1, "a"]).cycle(r) { a << _1 }; a }
t(3) { a = []; bx((1..2)).cycle(r) { a << _1 }; a }
t(3) { a = []; bx({ 1 => 2 }).cycle(r) { a << _1 }; a }
t(4) { a = bx([1, "a", 3, 4]); a[r] = 9; a }
t(4) { a = bx([1, 2]); a[r] = 9; a }
t(4) { a = bx([1.5]); a[r] = 9.5; a }
t(4) { a = bx(["a"]); a[r] = "z"; a }
t(4) { Struct.new(:a, :b).new(1.5, 2.5)[r * 0] }
t(4) { StringIO.new("abcdef").gets(r) }
t(4) { bx("ab") * r }
t(5) { bx(2.5).round(half: :even) }; t(5) { bx(2.5).round(half: :up) }; t(5) { bx(2.5).round(half: :down) }
t(5) { bx(Rational(5, 2)).round(half: :even) }; t(5) { bx(Rational(5, 2)).round(half: :up) }; t(5) { bx(Rational(5, 2)).round(half: :down) }
t(5) { r.round(half: :even) }; t(5) { r.round(-1, half: :up) }; t(5) { bx(Rational(25, 1)).round(-1, half: :even) }
class Q
  def round(half: nil) = [:q, half]
end
def f(v) = v.round(half: :even)
t(5) { [f(bx(Q.new)), f(r), f(bx(2.5))] }
t(6) { r[0] }
t(7) { Complex(0.0, 0.0).quo(0) }
t(7) { Complex(0.0, 0.0).quo(bx(0)) }

# the operator forms take the same values
p bx([1]) * r, "ab" * r
a = [1, 2, 3, 4]; a[r] = 0; p a

# a Rational receiver takes an Integer digit count only
class Q2
  def round(n = 0, half: nil) = [:q2, n, half]
end
def g(v, d) = v.round(d, half: :even)
t(5) { g(bx(Q2.new), 1) }
t(5) { g(bx(2.5), 1.0) }
t(5) { g(r, 1) }
t(5) { g(r, 1.0) }
t(5) { g(r, "2") }
t(5) { g(r, 0.4) }

# ...and the digit argument may be a local of any kind
class Money
  def round(n = 0, half: nil) = "money #{n} #{half}"
end
def mb(v) = [v, 2.5, nil][0]
money = mb(Money.new)
q = mb(Rational(5, 2))
y = "cents"
puts money.round(y, half: :up)
app = +"ce"; app << "nts"
t(5) { money.round(app, half: :up) }
t(5) { q.round(app, half: :up) }
sym = :a
ary = [1]
hsh = { 1 => 2 }
nl = nil
fl = 1.5
big = 2**70
int = 1
t(5) { money.round(sym, half: :up) }; t(5) { q.round(sym, half: :up) }
t(5) { money.round(ary, half: :up) }; t(5) { q.round(ary, half: :up) }
t(5) { money.round(hsh, half: :up) }; t(5) { q.round(hsh, half: :up) }
t(5) { money.round(nl, half: :up) }; t(5) { q.round(nl, half: :up) }
t(5) { money.round(fl, half: :up) }; t(5) { q.round(fl, half: :up) }
t(5) { money.round(big, half: :up) }
t(5) { money.round(int, half: :up) }; t(5) { q.round(int, half: :up) }

# a StringIO line limit that truncates to zero is refused before the lines are read
def lines
  out = []
  yield(out)
  out.first(3)
end
half = Rational(1, 2)
two = Rational(5, 2)
[half, two].each do |lim|
  t(6) { lines { |o| StringIO.new("ab\ncd\n").each_line(lim) { |l| o << l; break if o.size > 5 } } }
  t(6) { lines { |o| StringIO.new("ab\ncd\n").each_line(bx(lim)) { |l| o << l; break if o.size > 5 } } }
  t(6) { lines { |o| StringIO.new("ab\ncd\n").each_line("\n", lim) { |l| o << l; break if o.size > 5 } } }
  t(6) { lines { |o| StringIO.new("ab\ncd\n").each(lim) { |l| o << l; break if o.size > 5 } } }
  t(6) { lines { |o| StringIO.new("ab\ncd\n").each_line(lim, chomp: true) { |l| o << l; break if o.size > 5 } } }
  t(6) { StringIO.new("ab\n").gets(lim) }
  t(6) { StringIO.new("ab\n").readline("\n", lim) }
  t(6) { StringIO.new("ab\n").readlines(lim) }
end

# a boxed BigRational index is truncated exactly
def mixed(v) = [v, "s", nil][0]
big = Rational(2**65 - 1, 2**64)
[4, 2**70 + 4, "abcd", [10, 20, 30], :wxyz].each do |v|
  t(7) { mixed(v)[mixed(big)] }
  t(7) { mixed(v)[mixed(-big)] }
end

# a boxed part that is neither an Integer nor a Bignum is no Integer part
class Twice < Numeric; def to_f = 2.0; end
[Rational(2**70 + 1, 2), Twice.new].each do |part|
  v = mixed(part)
  t(8) { [Complex.rect(v, 1).real, Complex.rect(1, v).imaginary, Complex.rect(v).real, Complex.polar(v, 0).real].map { |x| x.is_a?(Integer) } }
end

# Complex.polar of a whole Rational part keeps it a Rational at an exact angle
def pol(w)
  [w.real, w.imaginary, (w.real / 4).to_f, (w.imaginary / 4).to_f]
end
z = Complex(3r, 1)
quarter = Math::PI / 2
t(9) { pol(Complex.polar(z.real, 0)) }
t(9) { pol(Complex.polar(z.real)) }
t(9) { pol(Complex.polar("6/2".to_c.real, 0.0)) }
t(9) { pol(Complex.polar(1ri.imaginary, 0r)) }
t(9) { pol(Complex.polar(z.real, mixed(0))) }
t(9) { pol(Complex.polar(z.real, quarter)) }
t(9) { pol(Complex.polar(z.real, Math::PI)) }
t(9) { pol(Complex.polar(Complex(3r, 0))) }
t(9) { pol(Complex.polar(mixed(Complex(3r, 0)), 0)) }
t(9) { Complex.polar(z.real, 1).real.class }
t(9) { Complex.polar(mixed(Rational(1, 2)), 0).real.is_a?(Integer) }
t(9) { Complex.polar(mixed(Rational(2**70 + 1, 2)), 0).real.is_a?(Integer) }

# a whole BigRational part still compares exactly
x = Rational(2**70, 1)
bx70 = mixed(x)
t(10) { (Complex.rect(x) + 1).real > x - 1 }
t(10) { (Complex.rect(bx70) + 1).real > x - 1 }
t(10) { (Complex.rect(bx70, 1) + 1).real > x - 1 }
t(10) { (Complex.polar(bx70, 0) + 1).real > x - 1 }

# Complex.polar of a whole Rational magnitude, typed or boxed, at the exact
# angles; a zero magnitude is the real part at each of them
def parts(z)
  [z.real.class, z.real, z.real / 4, z.imaginary.class, z.imaginary, z.imaginary / 4]
end
quart = Math::PI / 2
three = Rational(3, 1)
none = Rational(0, 1)
t(11) { parts(Complex.polar(0r, Math::PI / 2)) }
t(11) { parts(Complex.polar(none, quart)) }
t(11) { parts(Complex.polar(mixed(0r), quart)) }
t(11) { parts(Complex.polar(Complex(0r, 1).real, quart)) }
t(11) { parts(Complex.polar(mixed(0r), mixed(quart))) }
t(11) { parts(Complex.polar(0r, Math::PI)) }
t(11) { parts(Complex.polar(mixed(0r), Math::PI)) }
t(11) { parts(Complex.polar(0r, 0)) }
t(11) { parts(Complex.polar(3r, 0)) }
t(11) { parts(Complex.polar(three, 0)) }
t(11) { parts(Complex.polar(3r, mixed(0))) }
t(11) { parts(Complex.polar(three, mixed(0))) }
t(11) { parts(Complex.polar(3r)) }
t(11) { parts(Complex.polar(3r, quart)) }
t(11) { parts(Complex.polar(3r, Math::PI)) }
t(11) { parts(Complex.polar(mixed(3r), 0)) }
