# Math.ldexp's exponent typed a Bignum (made from one) whose value fits is
# that value; only one that does not fit raises RangeError.
z = 2**70
e = z.bit_length - 100
p Math.ldexp(1.5, e)
f = z - z - 27
p Math.ldexp(1.5, f)
p Math.ldexp(1.0, z - z + 3)
p((Math.ldexp(1.5, z) rescue $!.class))
