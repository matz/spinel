# A program whose exponents are Integers and whose only Complex sits in
# Integer#fdiv's is_a?(Complex) arm makes no Complex: Math.sqrt and fdiv of a
# boxed value of unknown class answer Floats (complex_check_integer_exponent
# checks the values).
def digits(n) = 10**n
def modpow(b, e, m) = b.pow(e, m)
p digits(3), modpow(4, 13, 497), 3.fdiv(8)
v = Marshal.load(Marshal.dump(16))
puts Math.sqrt(v) if v.is_a?(Numeric)
puts v.fdiv(4) if v.is_a?(Numeric)
