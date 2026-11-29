# Integer#fdiv where either is a Bignum is CRuby's quotient too: a Bignum
# over a Fixnum divides as Floats while the receiver's is finite, and
# anything else takes the scaled Integer quotient.
x = 2**100 + 12345
y = 3**40 + 7
p x.fdiv(y), x.fdiv(7), (-x).fdiv(y), y.fdiv(x), x.fdiv(2**53 + 1)
p (2**2000 + 1).fdiv(3), 3.fdiv(2**2000), (2**1100 + 1).fdiv(2**1090 + 3)
p 0.fdiv(-(2**70)), (2**70).fdiv(0), (2**70).fdiv(0.0), (2**70).fdiv(Rational(1, 3))
b = [2**100 + 12345, "s"][ARGV.size]
p b.fdiv(y), b.fdiv(3**41)
