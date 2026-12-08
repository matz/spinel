# spinel: int64
# Under --int-overflow=promote an Integer's `>>` by a negative count shifts
# left into a Bignum, as `<<` does, where it raised the RangeError of the
# default mode.
def pass(x) = x

p((1) >> (-63))
p((1) >> (-64))
p((-2147483648) >> (-64))
p((4611686018427387904) >> (-1))
p(pass(1) >> pass(-64))
x = 3
y = -70
p(x >> y)
p(-x >> y)
p(x >> 1)
p(x >> 70)
p(-x >> 70)
p((-5) >> 1.5)
z = 1
z >>= -64
p z
