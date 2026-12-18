# Math.ldexp's exponent typed a Bignum (made from one) whose value fits a C
# int is that value; one past a C long raises RangeError
# (test/math_ldexp_exponent_past_int.rb covers one past an int).
z = 2**70
e = z.bit_length - 100
p Math.ldexp(1.5, e)
f = z - z - 27
p Math.ldexp(1.5, f)
p Math.ldexp(1.0, z - z + 3)
p((Math.ldexp(1.5, z) rescue $!.class))
