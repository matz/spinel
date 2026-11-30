# spinel: int64
# to_r and rationalize on a Bignum held in a boxed slot: the Bignum over 1.
x = 2**70
x = nil if ARGV.size > 99
p x.to_c
p x.to_r
p x.rationalize
p x.rationalize(Rational(1, 100))
y = -(2**80)
y = nil if ARGV.size > 99
p y.to_r, (y.to_r + 1)
