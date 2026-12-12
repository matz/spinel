# spinel: int64 -- -2^63 is an Integer past 2^31; not run on a 32-bit target
# --int-overflow=promote: a gcd or lcm of -2**63 whose magnitude is 2**63 or
# more is a Bignum. (promote-only: the default mode raises RangeError here.)
m = -9223372036854775808
p 7.gcd(m)
p m.gcd(m)
p 0.gcd(m)
p m.gcd(0)
p 7.lcm(m)
p m.gcdlcm(2)
