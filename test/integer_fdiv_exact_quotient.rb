# spinel: int64
# Integer#fdiv by an Integer is CRuby's exact quotient, not the receiver's
# Float over the divisor's: past 2**53 the two are divided by their gcd
# first, and a divisor a Float does not hold exactly takes the quotient of
# the receiver scaled to 128 bits by the divisor scaled to 64.
p 9007199254740993.fdiv(3)
p 253289425.fdiv(4611686018427386598)
p 9007199254740993.to_f / 3
p 3081012064131973355.fdiv(-547416547354995640)
p 7594328.fdiv(-717912189393005876), (-2).fdiv(443610139352253214)
p 4611686018427387903.fdiv(9007199254740993), (-4611686018427387904).fdiv(3)
p 7.fdiv(2), -7.fdiv(2), 7.fdiv(0), 0.fdiv(0).nan?, 7.fdiv(2.5), 7.fdiv(Rational(1, 3))
# a boxed receiver takes the same quotient
x = [9007199254740993, "s"][ARGV.size]
p x.fdiv(3), x.fdiv(-717912189393005876)
# -2**63, whose abs an Integer that is not promoted cannot hold
m = -9223372036854775807 - 1
p m.fdiv(2), m.fdiv(3), m.fdiv(4611686018427386905), 3.fdiv(m), m.fdiv(m), m.fdiv(-9223372036854775807), 9223372036854775807.fdiv(m)
