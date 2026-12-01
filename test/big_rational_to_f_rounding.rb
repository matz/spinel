# A Bignum Rational's to_f is the nearest Float to its value, rounded once.
p Rational(1, 10**23).to_f
p Rational(3, 10**25).to_f
p Rational(10**30 + 1, 10**7).to_f
p Rational(2**80, 3).to_f
p Rational(-1, 10**23).to_f, Rational(1, -(10**23)).to_f
p Rational(2**70 + 1, 2**70).to_f
p Rational(10**400, 10**399 + 1).to_f
p Rational(1, 3 * 10**30).to_f
