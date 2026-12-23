# spinel: int64
# Under --int-overflow=promote -x, x.abs2 and x.div(-1) are Bignums when the
# result leaves the word, as `0 - x`, `x * x` and `x / -1` already were. They
# were typed Integer and took the raising helpers, so -(-2**63),
# 4294967296.abs2 and (-2**63).div(-1) raised RangeError with a literal or an
# element receiver.
p(-(-9223372036854775808))
p 4294967296.abs2
p (-9223372036854775808).div(-1)
a = [-9223372036854775807 - 1, 4294967296, -1, 7]
p(-a[0])
p a[1].abs2
p a[0].div(a[2])
p a[0].div(-1)
p(-a[3])
p a[3].abs2
p a[3].div(2)
p(-(-7))
p 3037000499.abs2
p 7.div(-1)
MIN = -2**63
p(-MIN)
p MIN.div(-1)
p MIN.abs2

# the quotient of a block's value, beside a Float block's
def negated = yield / -1
p negated { -9223372036854775808 }
p negated { 0.5 }

# the difference from a block's value past the word, likewise
def short = 10 - yield
p short { -9223372036854775808 }
p short { 0.5 }
