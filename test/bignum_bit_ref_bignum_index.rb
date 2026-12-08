# spinel: int64
# Integer#[] on a value typed Bignum with an index typed Bignum: an index
# past the word reads the sign bit (0 or 1), a negative one past it 0, as
# CRuby answers, where converting the index raised RangeError.
def pass(x) = x
def at(x) = x

pass(1)
at(1)
p pass(9223372036854775808)[at(9223372036854775808)]
p pass(-18446744073709551616)[at(9223372036854775808)]
p pass(5)[at(9223372036854775808)]
p pass(-5)[at(9223372036854775808)]
p pass(-5)[at(-9223372036854775809)]
p pass(5)[at(0)]
p pass(18446744073709551616)[at(64)]
p pass(18446744073709551616)[at(63)]
p 5[at(9223372036854775808)]
p(-5[at(9223372036854775808)])
