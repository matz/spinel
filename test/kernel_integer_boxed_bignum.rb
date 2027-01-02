# Kernel#Integer of a boxed value that holds a Bignum answers the Bignum, as
# CRuby does, in the strict form and in the exception: false form; the small
# Integers and the Strings beside it still convert.
def conv(x) = Integer(x)
def conv_nil(x) = Integer(x, exception: false)
vals = [2**70, "12", 7, -(2**65)]
vals.each { |v| p conv(v) }
vals.each { |v| p conv_nil(v) }
p conv_nil("zz")
p Integer(vals[0]) + 1
p conv(vals[3]).class
