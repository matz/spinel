# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# Integer#ceil, floor and round with a negative digit count answer a
# Bignum where the multiple of the power of ten passes the 64-bit range.
p 1.ceil(-20)
p -1.floor(-20)
p 5.ceil(-19)
p 0.ceil(-20), -1.ceil(-20), 1.floor(-20), 5.floor(-19)
p 1234.ceil(-2), -1234.floor(-2), 1250.round(-2), -1250.round(-2)
p 1.round(-20), 4999999999999999999.round(-19)
p 5000000000000000000.round(-19)
p 9223372036854775807.ceil(-1)
p 1.truncate(-30)
d = [-20, 2][0]
p 7.ceil(d), 7.floor(d), (-7).floor(d), 7.round(d), 7.truncate(d)
