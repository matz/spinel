# `z&.bit_length` on a Bignum z returns the Integer, and nil for a nil z,
# as an argument to p and as a value.
z = 2**100
p z&.bit_length
p z&.even?
x = z&.bit_length
p x + 1

def big(f) = f ? 2**70 : nil
p big(true)&.bit_length
p big(false)&.bit_length
