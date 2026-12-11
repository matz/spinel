# spinel: int64
# Under --int-overflow=promote, Float#numerator and #denominator are the
# parts of the Float's exact Rational, a Bignum where one passes the word,
# as Float#to_r is (test/promote_float_to_r_exact.rb)
p((-1e-20).denominator)
p((-1e-20).numerator)
p 1e300.numerator
p 1e300.denominator
p 0.5.denominator
p Float::INFINITY.numerator
p Float::NAN.denominator
d = 1e-20.denominator
p d + 1
p d.class
a = [1e-20, :a]
p a[0].denominator
p a[0].numerator
def den(f) = f.denominator
p den(0.25)
p den(1e-30)
