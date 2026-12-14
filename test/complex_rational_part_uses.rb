# spinel: int64
def bx(v) = [v, "s"].first
def t
  p yield
rescue ZeroDivisionError => e
  p e.class
end

# an Integer zero divisor raises for a Rational part that is not whole
h = 1/2r
[Complex(h, h), Complex(1.5, h), Complex(2**53 * 1r, 1r), Complex(3r, 4r)].each do |z|
  t { z / 0 }
  t { z.quo(0) }
  t { bx(z) / 0 }
  t { z / bx(0) }
end

# equal values from different paths are one Hash key
z = Complex(3r, 4r)
w = Complex.rect(z.real, z.imaginary)
p w, w.real.class, z.eql?(w), { z => 1 }[w], [z, w].uniq.size
p Complex.rect(bx(3r), bx(4r)), Complex.rectangular(3r, bx(4r))
p Complex(bx(Complex(3, 0)), 4r).imaginary
p "3/1+4/1i".to_c, Complex("3/1+4/1i"), "6/2i".to_c
p z.eql?(Complex("3/1+4/1i"))
p (Complex(5/2r, 3r) + Complex(1/2r, 1r)).eql?(z), (Complex(3/2r, 2r) * 2).eql?(z)
p z.eql?(z * bx(Complex(1, 0))), z.eql?(z * bx(1r)), z.eql?(Complex(6r, 8r) * (1/2r))

# a boxed part is rooted where it is compared and consumed
x = bx(Complex(3r, 0))
y = bx(Complex(4r, 1r))
p x == 3r, 3r == x, x != 3r
case x
when 3r then p :hit
else p :miss
end
p x.real.polar, x.real.coerce(2r), (bx(3r) + 0r).coerce(2r)
p x.real + y.real, [x.real, y.real], { x.real => y.real }

# and converts as the Float part did
r = x.real
p format("%d %i %x %c", r, r, r, y.real)
p [r].pack("l"), rand(r).class
p 1.upto(r).to_a, 5.downto(r).to_a

# a Rational with a zero denominator, as a Marshal payload can load, is refused
def refused
  yield
  :done
rescue TypeError, ArgumentError, ZeroDivisionError
  :refused
end
s = "\x04\bU:\rRational[\ai\x06i\x00".b
p refused { format("%d", Marshal.load(s)) }, refused { format("%c", Marshal.load(s)) }
p refused { [Marshal.load(s)].pack("l") }, refused { rand(Marshal.load(s)) }
p refused { 1.upto(Marshal.load(s)).to_a }, refused { 5.downto(Marshal.load(s)).to_a }

# a rounded numerator does not prove a whole Rational
["9007199254740993/2".to_c.real, "9007199254740993/2i".to_c.imaginary].each do |v|
  p v.class == Rational && v.denominator == 1
end

# a product with a boxed whole Rational keeps the class
p Complex(1r, 0) * bx(2r), bx(2r) * Complex(1r, 3), bx(Complex(1r, 3)) * bx(2r)
p Complex(1.5, 1) * bx(2r), bx(2r) * Complex(1.5, 1), Complex(3, 4) * bx(2r)

# a part with no flag can hold a rounded fraction
third = Complex(1, 0) / Complex(3, 0)
tr = (third * bx(Rational(2**53 - 1, 1))).real
p tr.class == Rational && tr.denominator == 1

# the limit is for the reduced quotient
["9007199254740992/2".to_c.real, "1-9007199254740992/2i".to_c.imaginary].each do |v|
  p v.class == Rational && v.denominator == 1, v.to_i
end
