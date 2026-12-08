# Under --int-overflow=promote a boxed Integer#div of -2**63 by -1 is the
# Bignum 2**63, and ceildiv, which divides by the negated divisor, answers
# -2**63 by 1, where both raised the default mode's RangeError.
def pass(x) = x
def by(x) = x

p pass(-9223372036854775808).div(by(-1))
p pass(-9223372036854775808).ceildiv(by(1))
p pass(-9223372036854775808).ceildiv(by(-1))
p pass(7).div(by(-1))
p pass(-7).ceildiv(by(2))
p pass(-9223372036854775807).div(by(-1))
