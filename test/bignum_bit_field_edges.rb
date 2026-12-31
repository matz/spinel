# spinel: int64
# Integer#[] on a Bignum at the ends of the word: the most negative start,
# a field below bit 0, and a Range whose width does not fit in a word.
n = 2**70 + 5
mn = [-9223372036854775807, 0][0] - 1
mx = [9223372036854775807, 0][0]
p((n[mn, 4] rescue [$!.class, $!.message]))
p((n[mn, -1] rescue [$!.class, $!.message]))
p((n[mn + 1, 4] rescue [$!.class, $!.message]))
p(((-n)[mn, 4] rescue [$!.class, $!.message]))
p((n[-3, 3]), n[-3, 4], (-n)[-3, 3], (-n)[-3, 4])
p((n[mn..mx] rescue [$!.class, $!.message]))
p((n[mn...mx] rescue [$!.class, $!.message]))
p((n[-1..mx] rescue [$!.class, $!.message]))
p((n[0..(mx - 1)] rescue [$!.class, $!.message]))
p((n[0...mx] rescue [$!.class, $!.message]))
# a beginless range up to a negative and a positive value's top bit
b = -(2**70)
p(b[..69], (b[..70] rescue $!.class), (2**70)[..69], ((2**70)[..70] rescue $!.class))
# a zero held as a Bignum at the most negative start
z = 2**70 - 2**70
p z[mn, -1], z[mn..], z[mn, 4]
