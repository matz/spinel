# spinel: int64
# Integer#bit_length of a receiver typed Bignum calls sp_bigint_bit_length.
# builtins/integer.rb's bit_length shifts the receiver 16 bits a pass, a new
# Bignum each pass, so a 634,000-bit receiver took a second for 10 calls.
a = 3 ** 400
b = -(3 ** 400)
c = 2 ** 64
d = -(2 ** 64)
e = -(2 ** 64) - 1
p a.bit_length, b.bit_length, c.bit_length, d.bit_length, e.bit_length

big = 3 ** 40000
x = 0
10.times { x += big.bit_length }
p x
p (-big).bit_length

# a word-sized Integer
n = 255
m = -256
p n.bit_length, m.bit_length, 0.bit_length, (2 ** 62).bit_length

# fdiv by an Integer calls bit_length on the reduced Bignum receiver
p (3 ** 4000).fdiv(12345) > 1.0e300
p (2 ** 70).fdiv(3)
