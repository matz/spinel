# spinel: int64 -- -2^63 is an Integer past 2^31; not run on a 32-bit target
# Integer#gcd with -2**63 on either side answers a word whenever the gcd
# fits one: only the gcd's own magnitude can leave int64, not an operand's.
m = -9223372036854775808
p 7.gcd(m)
p m.gcd(6)
p m.gcd(7)
p m.gcd(-1)
p (-1).gcd(m)
p 9223372036854775807.gcd(m)
p (-12).gcd(-18)
p 0.gcd(-5)
p Rational(m, 6)
p Rational(6, m)
