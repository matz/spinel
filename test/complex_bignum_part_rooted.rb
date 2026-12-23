# spinel: int64
# spinel: gc-stress
# A boxed Complex's rect / rectangular hold both parts while the result
# Array is made, and Complex == a boxed number compares against the boxed
# real part: under SPINEL_GC_STRESS=2 each is rooted while the next is made.
z = Complex(1, 2) * 2**40 * 8
w = [z, "s"].first
p w.rect
p w.rectangular
p w.rect.map(&:class)
c = Complex(1, 0) * 2**40 * 4
q = [c, "s"].first
p q == 2**42
p q == 2**42 + 1
p q == 7
x = [2**42, "s"].first
p x == c
p c == x
p [Complex(3, 0), "s"].first == 3
r = [Complex(Rational(1, 2), Rational(3, 4)), "s"].first
p r.rect, r.rect.map(&:class), r == Rational(1, 2)
# A Rational == / != / === a typed Complex boxes both sides: each is rooted
# while the other is made.
r = 3r
p r == c
p r != c
p r === c
p Rational(6, 2) == Complex(3, 0)
p Rational(1, 2) == Complex(Rational(1, 2), 0)
