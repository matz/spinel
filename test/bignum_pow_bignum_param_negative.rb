# A Bignum raised to an exponent a Bignum parameter holds: the parameter
# may hold a small negative Integer too, whose power is a Rational.
def pass(x) = x
p pass(9223372036854775808) ** pass(-1)
p pass(9223372036854775808) ** pass(2)
p pass(9223372036854775808).pow(pass(-2))
p pass(18446744073709551616) ** pass(1)
