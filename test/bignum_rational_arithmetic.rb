# Bignum arithmetic with a Rational, on either side, and pow by a Float or a Rational
big = 2**64
half = Rational(1, 2)
r = Rational(3, 2)
p big + half, big - half, big * half, big / half
p big % r, big.modulo(r), big.divmod(r), big.div(r), big.remainder(r), big.quo(r)
p big ** half, big ** Rational(2), big ** Rational(-1)
p big.pow(half), big.pow(0.5), big.pow(Rational(2)), big.pow(2), big.pow(-1), big.pow(3, 1000)
p half + big, half - big, half * big, half / big, half % big
@a = 2**64
@a -= Rational(1, 3)
p @a
x = big * r
p x.class, x.floor, x.to_f, x > big, x == 27670116110564327424
begin
  big / Rational(0)
rescue ZeroDivisionError => e
  p e.message
end
